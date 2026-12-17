//FBX 导入测试：类型推断、最小 ASCII FBX 导入与统计、meta 写出、非法文件拒绝
#include "资产测试辅助.h"

//获取资产元数据（类型文本与解析）
#include "Engine/EngineFoundation/src/asset/资产元数据.h"

namespace
{
	//最小 ASCII FBX 7.4（单三角网格 ＋ 单材质，无显式法线）
	std::string minimal_ascii_fbx(void)
	{
		return
			"; FBX 7.4.0 project file\n"
			"FBXHeaderExtension:  {\n"
			"\tFBXHeaderVersion: 1003\n"
			"\tFBXVersion: 7400\n"
			"}\n"
			"GlobalSettings:  {\n"
			"\tVersion: 1000\n"
			"\tProperties70:  {\n"
			"\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",1\n"
			"\t}\n"
			"}\n"
			"Objects:  {\n"
			"\tGeometry: 100, \"Geometry::Tri\", \"Mesh\" {\n"
			"\t\tVertices: *9 {\n"
			"\t\t\ta: 0,0,0,1,0,0,0,1,0\n"
			"\t\t}\n"
			"\t\tPolygonVertexIndex: *3 {\n"
			"\t\t\ta: 0,1,-3\n"
			"\t\t}\n"
			"\t}\n"
			"\tModel: 200, \"Model::Tri\", \"Mesh\" {\n"
			"\t\tVersion: 232\n"
			"\t\tProperties70:  {\n"
			"\t\t}\n"
			"\t}\n"
			"\tMaterial: 300, \"Material::Red\", \"\" {\n"
			"\t\tVersion: 102\n"
			"\t\tShadingModel: \"phong\"\n"
			"\t\tProperties70:  {\n"
			"\t\t\tP: \"DiffuseColor\", \"Color\", \"\", \"A\",0.8,0.1,0.1\n"
			"\t\t}\n"
			"\t}\n"
			"}\n"
			"Connections:  {\n"
			"\tC: \"OO\",200,0\n"
			"\tC: \"OO\",100,200\n"
			"\tC: \"OO\",300,200\n"
			"}\n";
	}
}

//类型推断与类型文本：.fbx 推断为 Fbx（大小写不敏感），文本 / 解析往返一致
TEST(Import_Fbx_Test, 类型推断与类型文本)
{
	SilverEngine::Asset_Type type = SilverEngine::Asset_Type::Mesh;
	ASSERT_TRUE(SilverEngine::asset_type_detect("模型.fbx", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Fbx);
	ASSERT_TRUE(SilverEngine::asset_type_detect("MODEL.FBX", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Fbx);
	EXPECT_STREQ(SilverEngine::asset_type_text(SilverEngine::Asset_Type::Fbx), "fbx");
	SilverEngine::Asset_Type parsed = SilverEngine::Asset_Type::Mesh;
	ASSERT_TRUE(SilverEngine::asset_type_parse("fbx", parsed));
	EXPECT_EQ(parsed, SilverEngine::Asset_Type::Fbx);
	//旧类型值保持不变（追加枚举不改旧值）
	EXPECT_EQ(static_cast<uint8_t>(SilverEngine::Asset_Type::Mesh), 0u);
	EXPECT_EQ(static_cast<uint8_t>(SilverEngine::Asset_Type::Config), 7u);
	EXPECT_EQ(static_cast<uint8_t>(SilverEngine::Asset_Type::Fbx), 8u);
}

//FBX 导入：自动推断类型、统计图元与各类数量、meta 写出且可回读
TEST(Import_Fbx_Test, FBX导入与元数据)
{
	//准备
	asset_test::clean("导FBX");
	asset_test::write_text("导FBX/三角.fbx", minimal_ascii_fbx());

	//自动推断导入
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导FBX");
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导FBX/三角.fbx"), options, report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Fbx);
	EXPECT_EQ(report.source, "三角.fbx");
	EXPECT_EQ(report.item_count, 1u);
	EXPECT_TRUE(report.content_hash_valid);
	//导入设置统计
	ASSERT_TRUE(report.import.contains("format"));
	EXPECT_EQ(report.import["format"].get<std::string>(), "fbx");
	EXPECT_EQ(report.import["meshes"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["materials"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["bones"].get<uint32_t>(), 0u);
	EXPECT_EQ(report.import["animations"].get<uint32_t>(), 0u);

	//meta 写出并可回读
	SilverEngine::Asset_Meta meta;
	ASSERT_TRUE(SilverEngine::asset_meta_read(asset_test::root_text("导FBX/三角.fbx.meta"), meta));
	EXPECT_EQ(meta.id, report.id);
	EXPECT_EQ(meta.type, SilverEngine::Asset_Type::Fbx);
	EXPECT_EQ(meta.source, "三角.fbx");

	//再次导入沿用标识
	SilverEngine::Import_Report again;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导FBX/三角.fbx"), options, again));
	EXPECT_EQ(again.id, report.id);
}

//非法 FBX：解析失败拒绝并写入原因，不产生 meta
TEST(Import_Fbx_Test, 非法FBX拒绝)
{
	asset_test::clean("导FBX坏");
	asset_test::write_text("导FBX坏/坏.fbx", "not a fbx file");
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导FBX坏");
	SilverEngine::Import_Report report;
	EXPECT_FALSE(SilverEngine::asset_import_file(asset_test::root_text("导FBX坏/坏.fbx"), options, report));
	EXPECT_FALSE(report.ok);
	EXPECT_FALSE(report.message.empty());
	SilverEngine::Asset_Meta meta;
	EXPECT_FALSE(SilverEngine::asset_meta_read(asset_test::root_text("导FBX坏/坏.fbx.meta"), meta));
}
