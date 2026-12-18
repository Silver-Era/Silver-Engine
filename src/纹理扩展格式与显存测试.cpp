//纹理扩展格式与显存测试（2026-12-18）：WebP 文件加载、尺寸上限与降采样配置、显存估算诊断
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"

using namespace byjy_render_test;

namespace
{
	//4×4 无损 WebP 夹具（与 Foundation 测试同一份字节）
	std::vector<uint8_t> texture_ext_webp(void)
	{
		return {
			0x52, 0x49, 0x46, 0x46, 0x2C, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50,
			0x56, 0x50, 0x38, 0x4C, 0x1F, 0x00, 0x00, 0x00, 0x2F, 0x03, 0xC0, 0x00,
			0x00, 0x1F, 0x20, 0x10, 0x48, 0xDE, 0x1F, 0x3A, 0x8D, 0xF9, 0x17, 0x10,
			0x14, 0xFC, 0x1F, 0xDD, 0xFC, 0x47, 0x64, 0x0F, 0xE0, 0x5A, 0xF0, 0x11,
			0xFD, 0x0F, 0x06, 0x00 };
	}

	//写二进制文件（纯 ASCII 目录）
	void texture_ext_write(const std::string& path, const std::vector<uint8_t>& bytes)
	{
		std::error_code code;
		std::filesystem::create_directories(std::filesystem::path(path).parent_path(), code);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	}
}

//WebP 经 texture_load_file 加载并计入显存估算
TEST(Renderer_Texture_Ext_Test, WebP加载与显存估算)
{
	const std::string path = "out/texture_ext_test/quad.webp";
	texture_ext_write(path, texture_ext_webp());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	const uint64_t baseline = renderer.resource().texture_memory_estimate();
	EXPECT_GT(baseline, 0u);
	uint64_t texture = 0;
	ASSERT_TRUE(renderer.resource().texture_load_file(texture, path));
	uint32_t width = 0;
	uint32_t height = 0;
	ASSERT_TRUE(renderer.resource().texture_size(texture, &width, &height));
	EXPECT_EQ(width, 4u);
	EXPECT_EQ(height, 4u);
	EXPECT_GT(renderer.resource().texture_memory_estimate(), baseline);
	renderer.resource().texture_unload(texture);
	EXPECT_EQ(renderer.resource().texture_memory_estimate(), baseline);
}

//配置 texture_max_size 与 texture_downscale：超限拒绝 / 降采样到上限内
TEST(Renderer_Texture_Ext_Test, 尺寸上限与降采样配置)
{
	const std::string path = "out/texture_ext_test/quad.webp";
	texture_ext_write(path, texture_ext_webp());
	//超限且不降采样：加载失败
	SilverEngine::Renderer reject_renderer;
	SilverEngine::Renderer_Config reject_config = hidden_config();
	reject_config.texture_max_size = 2;
	reject_config.texture_downscale = false;
	ASSERT_TRUE(reject_renderer.init(reject_config));
	uint64_t texture = 0;
	EXPECT_FALSE(reject_renderer.resource().texture_load_file(texture, path));
	EXPECT_EQ(texture, 0u);
	//超限且启用降采样：4×4 → 2×2
	SilverEngine::Renderer scale_renderer;
	SilverEngine::Renderer_Config scale_config = hidden_config();
	scale_config.texture_max_size = 2;
	scale_config.texture_downscale = true;
	ASSERT_TRUE(scale_renderer.init(scale_config));
	ASSERT_TRUE(scale_renderer.resource().texture_load_file(texture, path));
	uint32_t width = 0;
	uint32_t height = 0;
	ASSERT_TRUE(scale_renderer.resource().texture_size(texture, &width, &height));
	EXPECT_EQ(width, 2u);
	EXPECT_EQ(height, 2u);
	scale_renderer.resource().texture_unload(texture);
}
