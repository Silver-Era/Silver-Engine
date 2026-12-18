//图像加载器扩展格式测试（2026-12-18）：WebP / DDS（BC1、BC3）/ KTX2（未压缩、Basis ETC1S）与降采样选项
#include <gtest/gtest.h>

//获取图像加载器
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"

namespace
{
	//临时目录（纯 ASCII，避免窄路径受系统代码页影响）
	std::string image_ext_path(const std::string& name)
	{
		return std::string("out/image_ext_test/") + name;
	}

	//写二进制文件（目录自动创建）
	void image_ext_write(const std::string& name, const std::vector<uint8_t>& bytes)
	{
		std::error_code code;
		const std::string path = image_ext_path(name);
		std::filesystem::create_directories(std::filesystem::path(path).parent_path(), code);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	}

	//小端写入工具
	void put_u16(std::vector<uint8_t>& bytes, size_t offset, uint16_t value)
	{
		bytes[offset] = static_cast<uint8_t>(value & 0xFF);
		bytes[offset + 1] = static_cast<uint8_t>((value >> 8) & 0xFF);
	}

	//小端 32 位写入
	void put_u32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value)
	{
		for (size_t index = 0; index < 4; ++index)
			bytes[offset + index] = static_cast<uint8_t>((value >> (index * 8)) & 0xFF);
	}

	//小端 64 位写入
	void put_u64(std::vector<uint8_t>& bytes, size_t offset, uint64_t value)
	{
		for (size_t index = 0; index < 8; ++index)
			bytes[offset + index] = static_cast<uint8_t>((value >> (index * 8)) & 0xFF);
	}

	//4×4 无损 WebP 夹具（四象限红 / 绿 / 蓝 / 白；Pillow 生成）
	std::vector<uint8_t> webp_4x4(void)
	{
		return {
			0x52, 0x49, 0x46, 0x46, 0x2C, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50,
			0x56, 0x50, 0x38, 0x4C, 0x1F, 0x00, 0x00, 0x00, 0x2F, 0x03, 0xC0, 0x00,
			0x00, 0x1F, 0x20, 0x10, 0x48, 0xDE, 0x1F, 0x3A, 0x8D, 0xF9, 0x17, 0x10,
			0x14, 0xFC, 0x1F, 0xDD, 0xFC, 0x47, 0x64, 0x0F, 0xE0, 0x5A, 0xF0, 0x11,
			0xFD, 0x0F, 0x06, 0x00 };
	}

	//DDS 夹具（4×4 单块；fourcc 为 DXT1 / DXT5，块数据由调用方给出）
	std::vector<uint8_t> dds_4x4(const char* four_cc, const std::vector<uint8_t>& block)
	{
		std::vector<uint8_t> bytes(128 + block.size(), 0);
		memcpy(bytes.data(), "DDS ", 4);
		put_u32(bytes, 4, 124);
		put_u32(bytes, 8, 0x1007);
		put_u32(bytes, 12, 4);
		put_u32(bytes, 16, 4);
		put_u32(bytes, 20, static_cast<uint32_t>(block.size()));
		put_u32(bytes, 28, 1);
		put_u32(bytes, 76, 32);
		put_u32(bytes, 80, 0x4);
		memcpy(bytes.data() + 84, four_cc, 4);
		put_u32(bytes, 108, 0x1000);
		memcpy(bytes.data() + 128, block.data(), block.size());
		return bytes;
	}

	//KTX2 未压缩 RGBA8 夹具（4×4）
	std::vector<uint8_t> ktx2_rgba8_4x4(void)
	{
		std::vector<uint8_t> bytes(104 + 64, 0);
		const uint8_t identifier[12] = {
			0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A };
		memcpy(bytes.data(), identifier, 12);
		put_u32(bytes, 12, 37);   //VK_FORMAT_R8G8B8A8_UNORM
		put_u32(bytes, 16, 1);    //typeSize
		put_u32(bytes, 20, 4);    //width
		put_u32(bytes, 24, 4);    //height
		put_u32(bytes, 28, 0);    //depth
		put_u32(bytes, 32, 0);    //layerCount
		put_u32(bytes, 36, 1);    //faceCount
		put_u32(bytes, 40, 1);    //levelCount
		put_u32(bytes, 44, 0);    //supercompressionScheme
		put_u32(bytes, 48, 104);  //dfdByteOffset
		put_u32(bytes, 52, 0);    //dfdByteLength
		put_u32(bytes, 56, 104);  //kvdByteOffset
		put_u32(bytes, 60, 0);    //kvdByteLength
		put_u64(bytes, 64, 0);    //sgdByteOffset
		put_u64(bytes, 72, 0);    //sgdByteLength
		//level 0 索引（24 字节）
		put_u64(bytes, 80, 104);  //byteOffset
		put_u64(bytes, 88, 64);   //byteLength
		put_u64(bytes, 96, 64);   //uncompressedByteLength
		//4×4 像素（每像素 RGBA）
		for (size_t index = 0; index < 64; index += 4)
		{
			bytes[104 + index + 0] = 10;
			bytes[104 + index + 1] = 20;
			bytes[104 + index + 2] = 30;
			bytes[104 + index + 3] = 255;
		}
		return bytes;
	}

	//构造 24 位 BMP（8×4 纯白；供降采样选项测试）
	std::vector<uint8_t> bmp_8x4_white(void)
	{
		const uint32_t row_bytes = 24;
		const uint32_t file_size = 54 + row_bytes * 4;
		std::vector<uint8_t> bytes(file_size, 0);
		bytes[0] = 'B';
		bytes[1] = 'M';
		put_u32(bytes, 2, file_size);
		put_u32(bytes, 10, 54);
		put_u32(bytes, 14, 40);
		put_u32(bytes, 18, 8);
		put_u32(bytes, 22, 4);
		put_u16(bytes, 26, 1);
		put_u16(bytes, 28, 24);
		for (size_t offset = 54; offset < file_size; ++offset)
			bytes[offset] = 255;
		return bytes;
	}
}

//WebP：探测与解码 RGBA8
TEST(Texture_Image_Ext_Test, WebP探测与解码)
{
	const std::vector<uint8_t> bytes = webp_4x4();
	image_ext_write("quad.webp", bytes);
	SilverEngine::Texture_Image_Info probe;
	ASSERT_TRUE(SilverEngine::texture_image_probe(image_ext_path("quad.webp"), probe));
	EXPECT_EQ(probe.width, 4u);
	EXPECT_EQ(probe.height, 4u);
	EXPECT_EQ(probe.channels, 4u);

	std::vector<uint8_t> pixels;
	SilverEngine::Texture_Image_Info info;
	std::string error;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_ext_path("quad.webp"), pixels, info, &error));
	EXPECT_EQ(info.width, 4u);
	EXPECT_EQ(info.height, 4u);
	ASSERT_EQ(pixels.size(), 4u * 4u * 4u);
	//左上像素为红、右下像素为白（无损夹具）
	EXPECT_EQ(pixels[0], 255);
	EXPECT_EQ(pixels[1], 0);
	EXPECT_EQ(pixels[2], 0);
	const size_t last = pixels.size() - 4;
	EXPECT_EQ(pixels[last + 0], 255);
	EXPECT_EQ(pixels[last + 1], 255);
	EXPECT_EQ(pixels[last + 2], 255);
}

//DDS BC1 / BC3 解码
TEST(Texture_Image_Ext_Test, DDS_BC1与BC3解码)
{
	//BC1 纯红块：color0 = color1 = 0xF800（R5=31），索引全 0
	const std::vector<uint8_t> bc1_block = { 0x00, 0xF8, 0x00, 0xF8, 0x00, 0x00, 0x00, 0x00 };
	image_ext_write("red.dds", dds_4x4("DXT1", bc1_block));
	std::vector<uint8_t> pixels;
	SilverEngine::Texture_Image_Info info;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_ext_path("red.dds"), pixels, info));
	EXPECT_EQ(info.width, 4u);
	EXPECT_EQ(info.height, 4u);
	ASSERT_EQ(pixels.size(), 64u);
	for (size_t index = 0; index < 64; index += 4)
	{
		EXPECT_GT(pixels[index + 0], 240);
		EXPECT_LT(pixels[index + 1], 8);
		EXPECT_LT(pixels[index + 2], 8);
		EXPECT_EQ(pixels[index + 3], 255);
	}

	//BC3 纯蓝块（alpha = 200）：alpha 块 a0=a1=200 索引全 0；颜色块 color0=color1=0x001F（B5=31）
	const std::vector<uint8_t> bc3_block = {
		200, 200, 0, 0, 0, 0, 0, 0,
		0x1F, 0x00, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00 };
	image_ext_write("blue.dds", dds_4x4("DXT5", bc3_block));
	ASSERT_TRUE(SilverEngine::texture_image_load(image_ext_path("blue.dds"), pixels, info));
	ASSERT_EQ(pixels.size(), 64u);
	for (size_t index = 0; index < 64; index += 4)
	{
		EXPECT_LT(pixels[index + 0], 8);
		EXPECT_LT(pixels[index + 1], 8);
		EXPECT_GT(pixels[index + 2], 240);
		EXPECT_EQ(pixels[index + 3], 200);
	}
}

//KTX2 未压缩 RGBA8 解码
TEST(Texture_Image_Ext_Test, KTX2未压缩解码)
{
	image_ext_write("flat.ktx2", ktx2_rgba8_4x4());
	std::vector<uint8_t> pixels;
	SilverEngine::Texture_Image_Info info;
	ASSERT_TRUE(SilverEngine::texture_image_load(image_ext_path("flat.ktx2"), pixels, info));
	EXPECT_EQ(info.width, 4u);
	EXPECT_EQ(info.height, 4u);
	ASSERT_EQ(pixels.size(), 64u);
	EXPECT_EQ(pixels[0], 10);
	EXPECT_EQ(pixels[1], 20);
	EXPECT_EQ(pixels[2], 30);
	EXPECT_EQ(pixels[3], 255);
}

//KTX2 Basis ETC1S 转码（测试资源：kodim23_etc1s.ktx2，768×512）
TEST(Texture_Image_Ext_Test, KTX2_Basis转码)
{
	SilverEngine::Texture_Image_Info probe;
	ASSERT_TRUE(SilverEngine::texture_image_probe("resources/kodim23_etc1s.ktx2", probe));
	EXPECT_EQ(probe.width, 768u);
	EXPECT_EQ(probe.height, 512u);

	std::vector<uint8_t> pixels;
	SilverEngine::Texture_Image_Info info;
	std::string error;
	ASSERT_TRUE(SilverEngine::texture_image_load("resources/kodim23_etc1s.ktx2", pixels, info, &error))
		<< error;
	EXPECT_EQ(info.width, 768u);
	EXPECT_EQ(info.height, 512u);
	ASSERT_EQ(pixels.size(), 768u * 512u * 4u);
	//转码结果不应为全零
	uint32_t non_zero = 0;
	for (size_t index = 0; index < pixels.size(); index += 4)
		if (pixels[index] != 0 || pixels[index + 1] != 0 || pixels[index + 2] != 0)
			non_zero += 1;
	EXPECT_GT(non_zero, 1000u);
}

//超限策略：默认拒绝；启用降采样时等比缩小到上限内
TEST(Texture_Image_Ext_Test, 尺寸上限与降采样选项)
{
	image_ext_write("white.bmp", bmp_8x4_white());
	std::vector<uint8_t> pixels;
	SilverEngine::Texture_Image_Info info;
	std::string error;
	//超限且不降采样：拒绝
	SilverEngine::Texture_Load_Options reject;
	reject.max_size = 4;
	reject.downscale = false;
	EXPECT_FALSE(SilverEngine::texture_image_load_with_options(image_ext_path("white.bmp"), pixels, info, reject, &error));
	EXPECT_TRUE(pixels.empty());
	//超限且降采样：8×4 → 4×2
	SilverEngine::Texture_Load_Options scale;
	scale.max_size = 4;
	scale.downscale = true;
	ASSERT_TRUE(SilverEngine::texture_image_load_with_options(image_ext_path("white.bmp"), pixels, info, scale, &error))
		<< error;
	EXPECT_EQ(info.width, 4u);
	EXPECT_EQ(info.height, 2u);
	ASSERT_EQ(pixels.size(), 4u * 2u * 4u);
	EXPECT_EQ(pixels[0], 255);
	//默认上限 16384：未超限直接成功
	SilverEngine::Texture_Load_Options defaults;
	ASSERT_TRUE(SilverEngine::texture_image_load_with_options(image_ext_path("white.bmp"), pixels, info, defaults));
	EXPECT_EQ(info.width, 8u);
	EXPECT_EQ(info.height, 4u);
}
