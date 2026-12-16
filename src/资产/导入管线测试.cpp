//导入管线测试：六类导入、纹理深度校验、依赖收集、GUID 稳定、批量导入与类型推断
#include "资产测试辅助.h"

//获取关卡文本（关卡导入用例写盘）
#include "Engine/EngineSystem/src/world/data/scene/Level/关卡文本.h"

namespace
{
	//构造导入选项
	SilverEngine::Import_Options options_of(const std::string& root)
	{
		SilverEngine::Import_Options options;
		options.root = root;
		return options;
	}
}

//网格：OBJ 导入成功、统计顶点数、重复导入标识稳定
TEST(Import_Pipeline_Test, 网格导入与标识稳定)
{
	//准备
	asset_test::clean("导A");
	asset_test::write_text("导A/方盒.obj",
		"v -1 -1 0\nv 1 -1 0\nv 1 1 0\nv -1 1 0\nf 1 2 3\nf 1 3 4\n");

	//首次导入
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导A/方盒.obj"),
		options_of(asset_test::root_text("导A")), report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Mesh);
	EXPECT_EQ(report.source, "方盒.obj");
	EXPECT_EQ(report.item_count, 4u);
	EXPECT_TRUE(report.warnings.empty());

	//meta 已写出
	SilverEngine::Asset_Meta meta;
	ASSERT_TRUE(SilverEngine::asset_meta_read(asset_test::root_text("导A/方盒.obj.meta"), meta));
	EXPECT_EQ(meta.id, report.id);

	//再次导入沿用标识
	SilverEngine::Import_Report again;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导A/方盒.obj"),
		options_of(asset_test::root_text("导A")), again));
	EXPECT_EQ(again.id, report.id);
}

//纹理：深度校验（尺寸 / 通道 / 哈希）与设置推断
TEST(Import_Pipeline_Test, 纹理深度校验)
{
	//准备 2×2 BMP（文件名带 normal 约定，用于用途推断）
	asset_test::clean("导B");
	asset_test::write_bytes("导B/贴图_normal.bmp", asset_test::bmp_2x2());

	//导入
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导B/贴图_normal.bmp"),
		options_of(asset_test::root_text("导B")), report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Texture);
	EXPECT_EQ(report.item_count, 2u);
	//导入设置
	EXPECT_EQ(report.import["width"].get<uint32_t>(), 2u);
	EXPECT_EQ(report.import["height"].get<uint32_t>(), 2u);
	EXPECT_EQ(report.import["channels"].get<uint32_t>(), 3u);
	EXPECT_EQ(report.import["texture_type"].get<std::string>(), "normal");
	EXPECT_FALSE(report.import["srgb"].get<bool>());
	//内容哈希有效
	EXPECT_TRUE(report.content_hash_valid);
}

//材质：贴图依赖收集（贴图已导入时登记其标识）
TEST(Import_Pipeline_Test, 材质贴图依赖)
{
	//准备贴图与材质
	asset_test::clean("导C");
	asset_test::write_bytes("导C/贴图.bmp", asset_test::bmp_2x2());
	SilverEngine::Import_Report texture;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导C/贴图.bmp"),
		options_of(asset_test::root_text("导C")), texture));

	//材质引用贴图
	asset_test::write_text("导C/材质.mtl", "newmtl 甲\nKd 0.8 0.2 0.2\nmap_Kd 贴图.bmp\n");
	SilverEngine::Import_Report material;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导C/材质.mtl"),
		options_of(asset_test::root_text("导C")), material));
	EXPECT_EQ(material.type, SilverEngine::Asset_Type::Material);
	EXPECT_EQ(material.item_count, 1u);
	ASSERT_EQ(material.dependencies.size(), 1u);
	EXPECT_EQ(material.dependencies[0], texture.id);
}

//动画与骨架：合法通过、非法拒绝
TEST(Import_Pipeline_Test, 动画与骨架)
{
	//动画（合法）
	asset_test::clean("导D");
	asset_test::write_text("导D/走.anim",
		"{\"name\":\"走\",\"duration\":1.0,\"tracks\":[{\"bone\":\"root\",\"channel\":\"translation\","
		"\"keys\":[{\"time\":0,\"value\":[0,0,0]},{\"time\":1,\"value\":[1,0,0]}]}]}");
	SilverEngine::Import_Report animation;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导D/走.anim"),
		options_of(asset_test::root_text("导D")), animation));
	EXPECT_EQ(animation.item_count, 1u);

	//动画（非法：缺 duration）
	asset_test::write_text("导D/坏.anim", "{\"tracks\":[{\"bone\":\"root\",\"keys\":[{\"time\":0,\"value\":[0,0,0]}]}]}");
	SilverEngine::Import_Report bad_animation;
	EXPECT_FALSE(SilverEngine::asset_import_file(asset_test::root_text("导D/坏.anim"),
		options_of(asset_test::root_text("导D")), bad_animation));
	EXPECT_FALSE(bad_animation.message.empty());

	//骨架（合法）
	asset_test::write_text("导D/骨架.skeleton", "{\"bones\":[{\"name\":\"root\"}]}");
	SilverEngine::Import_Report skeleton;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导D/骨架.skeleton"),
		options_of(asset_test::root_text("导D")), skeleton));
	EXPECT_EQ(skeleton.item_count, 1u);
}

//关卡与清单：文本往返导入
TEST(Import_Pipeline_Test, 关卡与清单)
{
	//关卡：由写接口产出的文本再导入
	asset_test::clean("导E");
	SilverEngine::Level_Data level;
	level.name = "测试关卡";
	ASSERT_TRUE(SilverEngine::level_text_write(level, asset_test::root_text("导E/关卡.level")));
	SilverEngine::Import_Report level_report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导E/关卡.level"),
		options_of(asset_test::root_text("导E")), level_report));
	EXPECT_EQ(level_report.type, SilverEngine::Asset_Type::Level);

	//清单
	asset_test::write_text("导E/场景.txt", "mesh 方盒 方盒.obj\nplace 方盒 0 0 0 1 1 1\n");
	SilverEngine::Import_Report manifest_report;
	ASSERT_TRUE(SilverEngine::asset_import_file_as(asset_test::root_text("导E/场景.txt"),
		SilverEngine::Asset_Type::Manifest, options_of(asset_test::root_text("导E")),
		manifest_report));
	EXPECT_EQ(manifest_report.item_count, 1u);
}

//批量：整目录导入并汇总
TEST(Import_Pipeline_Test, 批量导入)
{
	//准备三类资产
	asset_test::clean("导F");
	asset_test::write_text("导F/方盒.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
	asset_test::write_text("导F/材质.mtl", "newmtl 甲\nKd 1 1 1\n");
	asset_test::write_bytes("导F/贴图.bmp", asset_test::bmp_2x2());

	//批量导入
	SilverEngine::Import_Batch_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_tree(asset_test::root_text("导F"),
		options_of(asset_test::root_text("导F")), report));
	EXPECT_EQ(report.imported, 3u);
	EXPECT_EQ(report.failed, 0u);
	ASSERT_EQ(report.reports.size(), 3u);
}

//类型推断：未知扩展名拒绝
TEST(Import_Pipeline_Test, 类型推断)
{
	//已知类型
	SilverEngine::Asset_Type type = SilverEngine::Asset_Type::Config;
	EXPECT_TRUE(SilverEngine::asset_type_detect("a.obj", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Mesh);
	EXPECT_TRUE(SilverEngine::asset_type_detect("a.PNG", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Texture);
	//未知类型
	EXPECT_FALSE(SilverEngine::asset_type_detect("a.unknown", type));
}
