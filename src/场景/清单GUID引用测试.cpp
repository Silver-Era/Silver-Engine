//清单 GUID 引用测试：@标识解析、非法标识拒绝、路径与标识混用、按资产库解析
#include "src/资产/资产测试辅助.h"

//获取场景清单
#include "Engine/EngineSystem/src/world/data/scene/Manifest/场景清单.h"
//获取清单资产解析
#include "Engine/EngineSystem/src/world/data/scene/Manifest/场景清单资产解析.h"

namespace
{
	//测试标识文本
	constexpr const char* manifest_id = "0000000000000000000000000000000a";

	//标识文本转标识
	SilverEngine::Asset_Id manifest_asset(void)
	{
		SilverEngine::Asset_Id id{};
		SilverEngine::asset_id_parse(manifest_id, id);
		return id;
	}
}

//解析：@标识写入引用结构
TEST(Manifest_Asset_Ref_Test, 标识引用解析)
{
	//写清单
	asset_test::clean("清单A");
	asset_test::write_text("清单A/场景.txt",
		"mesh 方盒 @" + std::string(manifest_id) + "\n"
		"place 方盒 0 0 0 1 1 1\n");

	//解析
	SilverEngine::Scene_Manifest manifest;
	ASSERT_TRUE(SilverEngine::scene_manifest_parse(asset_test::root_text("清单A/场景.txt"), manifest));
	ASSERT_EQ(manifest.meshes.size(), 1u);
	EXPECT_TRUE(manifest.meshes[0].by_asset);
	EXPECT_EQ(manifest.meshes[0].asset, manifest_asset());
	//原文保留
	EXPECT_EQ(manifest.meshes[0].path, "@" + std::string(manifest_id));
	ASSERT_EQ(manifest.places.size(), 1u);
}

//解析：非法标识拒绝
TEST(Manifest_Asset_Ref_Test, 非法标识拒绝)
{
	//短标识 / 非十六进制
	asset_test::clean("清单B");
	asset_test::write_text("清单B/短.txt", "mesh 方盒 @XYZ\nplace 方盒 0 0 0 1 1 1\n");
	SilverEngine::Scene_Manifest manifest;
	EXPECT_FALSE(SilverEngine::scene_manifest_parse(asset_test::root_text("清单B/短.txt"), manifest));

	//大写标识
	asset_test::write_text("清单B/大写.txt",
		"mesh 方盒 @0000000000000000000000000000000A\nplace 方盒 0 0 0 1 1 1\n");
	EXPECT_FALSE(SilverEngine::scene_manifest_parse(asset_test::root_text("清单B/大写.txt"), manifest));
}

//解析：路径与标识混用
TEST(Manifest_Asset_Ref_Test, 路径与标识混用)
{
	//一条路径、一条标识
	asset_test::clean("清单C");
	asset_test::write_text("清单C/场景.txt",
		"mesh 甲 甲.obj\n"
		"mesh 乙 @" + std::string(manifest_id) + "\n"
		"place 甲 0 0 0 1 1 1\n"
		"place 乙 1 0 0 1 1 1\n");

	//解析
	SilverEngine::Scene_Manifest manifest;
	ASSERT_TRUE(SilverEngine::scene_manifest_parse(asset_test::root_text("清单C/场景.txt"), manifest));
	ASSERT_EQ(manifest.meshes.size(), 2u);
	EXPECT_FALSE(manifest.meshes[0].by_asset);
	EXPECT_EQ(manifest.meshes[0].path, "甲.obj");
	EXPECT_TRUE(manifest.meshes[1].by_asset);
	EXPECT_EQ(manifest.meshes[1].asset, manifest_asset());
}

//解析：按资产库把标识改写为相对路径
TEST(Manifest_Asset_Ref_Test, 按资产库解析)
{
	//资产根：网格 ＋ meta
	asset_test::clean("清单D");
	asset_test::write_text("清单D/meshes/立方体.obj", "v 0 0 0\n");
	asset_test::write_meta("清单D", "meshes/立方体.obj", manifest_id, "mesh");
	//清单
	asset_test::write_text("清单D/场景.txt",
		"mesh 方盒 @" + std::string(manifest_id) + "\n"
		"place 方盒 0 0 0 1 1 1\n");

	//扫描资产库
	SilverEngine::Asset_Library library;
	SilverEngine::Asset_Scan_Report report;
	ASSERT_TRUE(library.scan(asset_test::root_text("清单D"), report));
	ASSERT_EQ(report.assets, 1u);

	//解析并改写
	SilverEngine::Scene_Manifest manifest;
	ASSERT_TRUE(SilverEngine::scene_manifest_parse(asset_test::root_text("清单D/场景.txt"), manifest));
	uint32_t unresolved = 1;
	ASSERT_TRUE(SilverEngine::scene_manifest_asset_resolve(manifest, library, &unresolved));
	EXPECT_EQ(unresolved, 0u);
	EXPECT_FALSE(manifest.meshes[0].by_asset);
	EXPECT_EQ(manifest.meshes[0].path, "meshes/立方体.obj");
}
