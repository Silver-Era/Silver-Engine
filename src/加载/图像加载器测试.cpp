//图像加载器测试：BMP / TGA / HDR 探测与解码、损坏与空文件拒绝、尺寸上限、内容哈希
#include <gtest/gtest.h>

//获取图像加载器
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"

namespace
{
	//临时文件目录（相对可执行文件目录）
	std::filesystem::path image_dir(void)
	{
		return std::filesystem::path(L"out") / std::filesystem::path(L"图像加载器测试");
	}

	//临时文件的宽字符路径
	std::filesystem::path image_wide(const std::string& name)
	{
		std::u8string u8(reinterpret_cast<const char8_t*>(name.data()), name.size());
		return image_dir() / std::filesystem::path(u8);
	}

	//临时文件的 UTF-8 窄路径（供接口入参）
	std::string image_text(const std::string& name)
	{
		return std::string("out/图像加载器测试/") + name;
	}

	//写二进制文件（目录自动创建）
	void write_bytes(const std::string& name, const std::vector<uint8_t>& bytes)
	{
		std::error_code code;
		std::filesystem::create_directories(image_dir(), code);
		std::ofstream file(image_wide(name), std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()),
			static_cast<std::streamsize>(bytes.size()));
	}

	//小端写入 32 位值
	void put_u32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value)
	{
		bytes[offset + 0] = static_cast<uint8_t>(value & 0xFFu);
		bytes[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFFu);
		bytes[offset + 2] = static_cast<uint8_t>((value >> 16) & 0xFFu);
		bytes[offset + 3] = static_cast<uint8_t>((value >> 24) & 0xFFu);
	}

	//构造 24 位 BMP（纯红；行按 4 字节对齐）
	std::vector<uint8_t> bmp_build(uint32_t width, uint32_t height)
	{
		//每行字节数（4 字节对齐）
		const uint32_t row_bytes = ((width * 3u + 3u) / 4u) * 4u;
		//像素区与文件总长
		const uint32_t pixel_bytes = row_bytes * height;
		const uint32_t file_size = 54u + pixel_bytes;
		//文件缓冲
		std::vector<uint8_t> bytes(file_size, 0);
		//文件头
		bytes[0] = 'B';
		bytes[1] = 'M';
		put_u32(bytes, 2, file_size);
		put_u32(bytes, 10, 54u);
		//信息头
		put_u32(bytes, 14, 40u);
		put_u32(bytes, 18, width);
		put_u32(bytes, 22, height);
		bytes[26] = 1;
		bytes[28] = 24;
		put_u32(bytes, 34, pixel_bytes);
		//像素（BGR；纯红）
		for (uint32_t row = 0; row < height; ++row)
		{
			for (uint32_t column = 0; column < width; ++column)
			{
				const size_t offset = 54u + static_cast<size_t>(row) * row_bytes +
					static_cast<size_t>(column) * 3u;
				bytes[offset + 0] = 0;
				bytes[offset + 1] = 0;
				bytes[offset + 2] = 255;
			}
		}
		return bytes;
	}

	//构造 24 位未压缩 TGA（纯绿）
	std::vector<uint8_t> tga_build(uint32_t width, uint32_t height)
	{
		//18 字节头 ＋ 像素
		std::vector<uint8_t> bytes(18u + static_cast<size_t>(width) * height * 3u, 0);
		//图像类型：未压缩真彩色
		bytes[2] = 2;
		//宽高（小端）
		bytes[12] = static_cast<uint8_t>(width & 0xFFu);
		bytes[13] = static_cast<uint8_t>((width >> 8) & 0xFFu);
		bytes[14] = static_cast<uint8_t>(height & 0xFFu);
		bytes[15] = static_cast<uint8_t>((height >> 8) & 0xFFu);
		//像素深度与来源位
		bytes[16] = 24;
		bytes[17] = 0x20;
		//像素（BGR；纯绿）
		for (uint32_t row = 0; row < height; ++row)
		{
			for (uint32_t column = 0; column < width; ++column)
			{
				const size_t offset = 18u + (static_cast<size_t>(row) * width + column) * 3u;
				bytes[offset + 0] = 0;
				bytes[offset + 1] = 255;
				bytes[offset + 2] = 0;
			}
		}
		return bytes;
	}

	//构造 1×1 Radiance HDR（非 RLE 平坦像素）
	std::vector<uint8_t> hdr_build(void)
	{
		//文件头
		const std::string header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n";
		//头字节 ＋ 单个 RGBe 像素
		std::vector<uint8_t> bytes(header.begin(), header.end());
		bytes.push_back(128);
		bytes.push_back(64);
		bytes.push_back(32);
		bytes.push_back(129);
		return bytes;
	}
}

//BMP：探测尺寸与通道，解码为 RGBA8 且颜色正确
TEST(Texture_Image_Test, BMP探测与解码)
{
	//写 2×2 纯红 BMP
	write_bytes("红色.bmp", bmp_build(2, 2));

	//探测
	SilverEngine::Texture_Image_Info info;
	ASSERT_TRUE(SilverEngine::texture_image_probe(image_text("红色.bmp"), info));
	EXPECT_EQ(info.width, 2u);
	EXPECT_EQ(info.height, 2u);
	EXPECT_EQ(info.channels, 3u);
	EXPECT_EQ(info.bits_per_channel, 8u);
	EXPECT_FALSE(info.is_hdr);

	//解码
	std::vector<uint8_t> pixels;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_text("红色.bmp"), pixels, info));
	ASSERT_EQ(pixels.size(), 16u);
	//首个像素为不透明纯红
	EXPECT_EQ(pixels[0], 255u);
	EXPECT_EQ(pixels[1], 0u);
	EXPECT_EQ(pixels[2], 0u);
	EXPECT_EQ(pixels[3], 255u);
}

//TGA：探测与解码
TEST(Texture_Image_Test, TGA探测与解码)
{
	//写 2×2 纯绿 TGA
	write_bytes("绿色.tga", tga_build(2, 2));
	//探测与解码
	SilverEngine::Texture_Image_Info info;
	ASSERT_TRUE(SilverEngine::texture_image_probe(image_text("绿色.tga"), info));
	EXPECT_EQ(info.width, 2u);
	EXPECT_EQ(info.channels, 3u);
	std::vector<uint8_t> pixels;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_text("绿色.tga"), pixels, info));
	ASSERT_EQ(pixels.size(), 16u);
	//首个像素为不透明纯绿
	EXPECT_EQ(pixels[0], 0u);
	EXPECT_EQ(pixels[1], 255u);
	EXPECT_EQ(pixels[2], 0u);
	EXPECT_EQ(pixels[3], 255u);
}

//HDR：识别为 HDR 且位深 32，解码出 4 通道像素
TEST(Texture_Image_Test, HDR探测与解码)
{
	//写 1×1 HDR
	write_bytes("高动态.hdr", hdr_build());
	//探测
	SilverEngine::Texture_Image_Info info;
	ASSERT_TRUE(SilverEngine::texture_image_probe(image_text("高动态.hdr"), info));
	EXPECT_EQ(info.width, 1u);
	EXPECT_TRUE(info.is_hdr);
	EXPECT_EQ(info.bits_per_channel, 32u);
	//解码
	std::vector<uint8_t> pixels;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_text("高动态.hdr"), pixels, info));
	ASSERT_EQ(pixels.size(), 4u);
}

//损坏 / 空 / 不存在：探测与解码均拒绝
TEST(Texture_Image_Test, 非法文件拒绝)
{
	//随机字节（无法识别）
	write_bytes("损坏.bin", { 1, 2, 3, 4, 5, 6, 7, 8 });
	//空文件
	write_bytes("空.bmp", {});
	//逐类校验
	SilverEngine::Texture_Image_Info info;
	std::vector<uint8_t> pixels;
	std::string error;
	EXPECT_FALSE(SilverEngine::texture_image_probe(image_text("损坏.bin"), info));
	EXPECT_FALSE(SilverEngine::texture_image_load(image_text("损坏.bin"), pixels, info, &error));
	EXPECT_FALSE(error.empty());
	EXPECT_FALSE(SilverEngine::texture_image_probe(image_text("空.bmp"), info));
	EXPECT_FALSE(SilverEngine::texture_image_probe(image_text("不存在.bmp"), info));
}

//尺寸上限：超限拒绝并给出原因
TEST(Texture_Image_Test, 尺寸上限拒绝)
{
	//写 2×2 BMP
	write_bytes("上限.bmp", bmp_build(2, 2));
	//上限 1 时拒绝
	SilverEngine::Texture_Image_Info info;
	std::vector<uint8_t> pixels;
	std::string error;
	EXPECT_FALSE(SilverEngine::texture_image_load(image_text("上限.bmp"), pixels, info, &error, 1));
	EXPECT_FALSE(error.empty());
	//上限 2 时通过
	EXPECT_TRUE(SilverEngine::texture_image_load(image_text("上限.bmp"), pixels, info, &error, 2));
}

//内存解码：BMP 字节解码为 RGBA8；空内存 / 非法字节 / 超限拒绝
TEST(Texture_Image_Test, 内存解码)
{
	//2×2 纯红 BMP 字节
	const std::vector<uint8_t> bytes = bmp_build(2, 2);
	SilverEngine::Texture_Image_Info info;
	std::vector<uint8_t> pixels;
	ASSERT_TRUE(SilverEngine::texture_image_load_memory(bytes.data(), bytes.size(), pixels, info));
	EXPECT_EQ(info.width, 2u);
	EXPECT_EQ(info.height, 2u);
	ASSERT_EQ(pixels.size(), 16u);
	EXPECT_EQ(pixels[0], 255u);
	EXPECT_EQ(pixels[1], 0u);
	EXPECT_EQ(pixels[2], 0u);
	EXPECT_EQ(pixels[3], 255u);

	//空内存拒绝并清空输出
	pixels.assign(4, 7);
	std::string error;
	EXPECT_FALSE(SilverEngine::texture_image_load_memory(nullptr, 0, pixels, info, &error));
	EXPECT_TRUE(pixels.empty());
	EXPECT_FALSE(error.empty());
	//非法字节拒绝
	const uint8_t junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	EXPECT_FALSE(SilverEngine::texture_image_load_memory(junk, sizeof(junk), pixels, info));
	//尺寸上限拒绝
	EXPECT_FALSE(SilverEngine::texture_image_load_memory(bytes.data(), bytes.size(), pixels, info, &error, 1));
}

//内容哈希：同文件稳定、不同文件不同
TEST(Texture_Image_Test, 内容哈希稳定)
{
	//写两份不同内容
	write_bytes("哈希甲.bmp", bmp_build(2, 2));
	write_bytes("哈希乙.bmp", tga_build(2, 2));
	//哈希计算
	uint64_t first = 0;
	uint64_t second = 0;
	uint64_t other = 0;
	ASSERT_TRUE(SilverEngine::texture_image_hash(image_text("哈希甲.bmp"), first));
	ASSERT_TRUE(SilverEngine::texture_image_hash(image_text("哈希甲.bmp"), second));
	ASSERT_TRUE(SilverEngine::texture_image_hash(image_text("哈希乙.bmp"), other));
	//同文件稳定、异文件不同
	EXPECT_EQ(first, second);
	EXPECT_NE(first, other);
	//缺失文件返回假
	EXPECT_FALSE(SilverEngine::texture_image_hash(image_text("哈希缺失.bmp"), first));
}
