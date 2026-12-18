//纹理扩展格式导入测试（2026-12-18）：.webp / .dds / .ktx2 类型推断与 WebP 导入统计
#include "资产测试辅助.h"

namespace
{
	//4×4 无损 WebP 夹具（与 Foundation 测试同一份字节）
	std::vector<uint8_t> webp_4x4_bytes(void)
	{
		return {
			0x52, 0x49, 0x46, 0x46, 0x2C, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50,
			0x56, 0x50, 0x38, 0x4C, 0x1F, 0x00, 0x00, 0x00, 0x2F, 0x03, 0xC0, 0x00,
			0x00, 0x1F, 0x20, 0x10, 0x48, 0xDE, 0x1F, 0x3A, 0x8D, 0xF9, 0x17, 0x10,
			0x14, 0xFC, 0x1F, 0xDD, 0xFC, 0x47, 0x64, 0x0F, 0xE0, 0x5A, 0xF0, 0x11,
			0xFD, 0x0F, 0x06, 0x00 };
	}
}

//扩展纹理扩展名推断为 Texture
TEST(Import_Texture_Ext_Test, 类型推断)
{
	SilverEngine::Asset_Type type = SilverEngine::Asset_Type::Mesh;
	ASSERT_TRUE(SilverEngine::asset_type_detect("贴图.webp", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Texture);
	ASSERT_TRUE(SilverEngine::asset_type_detect("贴图.DDS", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Texture);
	ASSERT_TRUE(SilverEngine::asset_type_detect("贴图.ktx2", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Texture);
}

//WebP 导入：探测 / 解码统计与 meta 写出
TEST(Import_Texture_Ext_Test, WebP导入)
{
	asset_test::clean("导WebP");
	asset_test::write_bytes("导WebP/四色.webp", webp_4x4_bytes());
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导WebP");
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导WebP/四色.webp"), options, report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Texture);
	EXPECT_EQ(report.import["width"].get<uint32_t>(), 4u);
	EXPECT_EQ(report.import["height"].get<uint32_t>(), 4u);
	EXPECT_EQ(report.import["channels"].get<uint32_t>(), 4u);
}

//非法 DDS 导入拒绝
TEST(Import_Texture_Ext_Test, 非法DDS拒绝)
{
	asset_test::clean("导DDS坏");
	asset_test::write_bytes("导DDS坏/坏.dds", { 'D', 'D', 'S', ' ', 1, 2, 3, 4 });
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导DDS坏");
	SilverEngine::Import_Report report;
	EXPECT_FALSE(SilverEngine::asset_import_file(asset_test::root_text("导DDS坏/坏.dds"), options, report));
	EXPECT_FALSE(report.ok);
}
