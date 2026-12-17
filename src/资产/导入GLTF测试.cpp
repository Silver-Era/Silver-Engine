//glTF 导入测试：统计信息（节点 / 网格 / 材质 / 纹理 / 图像 / Draco 标记）与外部图像依赖
#include "资产测试辅助.h"

namespace
{
	//最小 glTF（单三角网格 ＋ 基础色贴图引用外部图像；缓冲区为 data URI）
	std::string minimal_gltf(const std::string& image_uri)
	{
		return
			"{\"asset\":{\"version\":\"2.0\"},"
			"\"buffers\":[{\"byteLength\":42,\"uri\":\"data:application/octet-stream;base64,"
			"AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIA\"}],"
			"\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
			"{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
			"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
			"{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
			"\"images\":[{\"uri\":\"" + image_uri + "\"}],"
			"\"textures\":[{\"source\":0}],"
			"\"materials\":[{\"name\":\"mat\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}],"
			"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,"
			"\"material\":0,\"mode\":4}]}],"
			"\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
	}
}

//glTF 导入：统计字段完整、外部图像依赖被收集
TEST(Import_GLTF_Test, 统计与外部图像依赖)
{
	asset_test::clean("导GLTF");
	asset_test::write_bytes("导GLTF/gltf_scene/textures/albedo.bmp", asset_test::bmp_2x2());
	asset_test::write_text("导GLTF/gltf_scene/三角.gltf", minimal_gltf("textures/albedo.bmp"));

	//先导入外部图像，生成 meta 以便依赖收集命中
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导GLTF/gltf_scene");
	SilverEngine::Import_Report image_report;
	ASSERT_TRUE(SilverEngine::asset_import_file(
		asset_test::root_text("导GLTF/gltf_scene/textures/albedo.bmp"), options, image_report));
	EXPECT_TRUE(image_report.ok);

	//导入 glTF
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(
		asset_test::root_text("导GLTF/gltf_scene/三角.gltf"), options, report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Mesh);
	EXPECT_EQ(report.item_count, 1u);
	ASSERT_TRUE(report.import.contains("format"));
	EXPECT_EQ(report.import["format"].get<std::string>(), "gltf");
	EXPECT_EQ(report.import["nodes"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["meshes"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["materials"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["textures"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["images"].get<uint32_t>(), 1u);
	EXPECT_FALSE(report.import["draco"].get<bool>());
	//外部图像依赖命中已导入图像
	ASSERT_EQ(report.dependencies.size(), 1u);
	EXPECT_EQ(report.dependencies[0], image_report.id);
}

//非法 glTF：解析失败拒绝并写入原因
TEST(Import_GLTF_Test, 非法glTF拒绝)
{
	asset_test::clean("导GLTF坏");
	asset_test::write_text("导GLTF坏/坏.gltf", "not a gltf file");
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导GLTF坏");
	SilverEngine::Import_Report report;
	EXPECT_FALSE(SilverEngine::asset_import_file(
		asset_test::root_text("导GLTF坏/坏.gltf"), options, report));
	EXPECT_FALSE(report.ok);
	EXPECT_FALSE(report.message.empty());
}
