//渲染 FBX 静态测试：程序化资产构建、最小 ASCII FBX 文件加载、材质与内嵌贴图、清单分派与卸载
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染fbx加载.h"
#include "Engine/EngineRenderer/src/render/Scene/场景装配.h"

using namespace byjy_render_test;

namespace
{
	//临时文件目录
	const char* const FBX_TEST_DIR = "out/fbx_render_test/";

	//写文本文件（目录自动创建）
	void write_text(const std::string& name, const std::string& text)
	{
		std::error_code code;
		std::filesystem::create_directories(std::filesystem::path(FBX_TEST_DIR), code);
		std::ofstream file(std::string(FBX_TEST_DIR) + name, std::ios::binary | std::ios::trunc);
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}

	//清理临时目录
	void directory_clean(void)
	{
		std::error_code code;
		std::filesystem::remove_all(std::filesystem::path(FBX_TEST_DIR), code);
	}

	//构造 2×2 纯红 BMP 字节（作为内嵌贴图）
	std::vector<uint8_t> bmp_2x2_red(void)
	{
		const uint32_t row_bytes = 8;
		const uint32_t file_size = 54 + row_bytes * 2;
		std::vector<uint8_t> bytes(file_size, 0);
		bytes[0] = 'B';
		bytes[1] = 'M';
		bytes[2] = static_cast<uint8_t>(file_size & 0xFF);
		bytes[3] = static_cast<uint8_t>((file_size >> 8) & 0xFF);
		bytes[10] = 54;
		bytes[14] = 40;
		bytes[18] = 2;
		bytes[22] = 2;
		bytes[26] = 1;
		bytes[28] = 24;
		bytes[34] = static_cast<uint8_t>(row_bytes * 2);
		for (uint32_t row = 0; row < 2; ++row)
			for (uint32_t column = 0; column < 2; ++column)
				bytes[54 + row * row_bytes + column * 3 + 2] = 255;
		return bytes;
	}

	//最小 ASCII FBX 7.4（单三角网格 ＋ 单材质）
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
			"\t\t\ta: -1,-1,0,1,-1,0,-1,1,0\n"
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

	//程序化静态 FBX 资产（覆盖视口的四边形 ＋ 带内嵌贴图的材质）
	SilverEngine::Fbx_Asset static_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		SilverEngine::Fbx_Mesh mesh;
		mesh.name = "Quad";
		SilverEngine::Fbx_Primitive primitive;
		primitive.material = 0;
		primitive.data.vertices = {
			{ { -1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { -1.0f, 1.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
		};
		primitive.data.indices = { 0, 1, 2, 0, 2, 3 };
		mesh.primitives.push_back(primitive);
		asset.meshes.push_back(mesh);

		SilverEngine::Fbx_Texture texture;
		texture.name = "base";
		texture.embedded_bytes = bmp_2x2_red();
		texture.mime_type = "image/bmp";
		asset.textures.push_back(texture);

		SilverEngine::Fbx_Material material;
		material.name = "红材质";
		material.base_color[0] = 1.0f;
		material.base_color[1] = 1.0f;
		material.base_color[2] = 1.0f;
		material.base_color[3] = 1.0f;
		material.roughness = 0.4f;
		material.metallic = 0.2f;
		material.base_color_texture = 0;
		asset.materials.push_back(material);
		return asset;
	}

	//统计两帧像素差异数
	uint32_t pixel_diff_count(const std::vector<uint8_t>& left, const std::vector<uint8_t>& right)
	{
		if (left.size() != right.size())
			return 0;
		uint32_t count = 0;
		for (size_t index = 0; index < left.size(); index += 4)
		{
			if (left[index] != right[index] || left[index + 1] != right[index + 1]
				|| left[index + 2] != right[index + 2])
				count += 1;
		}
		return count;
	}
}

//程序化资产：静态网格分段构建、材质与内嵌贴图创建、可绘制并卸载
TEST(Renderer_FBX_Static_Test, 程序化静态资产构建与绘制)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	const SilverEngine::Fbx_Asset asset = static_asset();
	//网格
	SilverEngine::Mesh_Handle mesh = 0;
	bool skinned = true;
	uint32_t bone_count = 99;
	ASSERT_TRUE(SilverEngine::fbx_mesh_build(renderer, asset, mesh, &skinned, &bone_count));
	ASSERT_NE(mesh, 0u);
	EXPECT_FALSE(skinned);
	EXPECT_EQ(bone_count, 0u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 4u);
	EXPECT_EQ(index_count, 6u);

	//材质与贴图
	std::vector<SilverEngine::Material_Handle> materials;
	std::vector<std::string> names;
	std::vector<uint64_t> textures;
	ASSERT_TRUE(SilverEngine::fbx_material_build(renderer, asset, std::string(FBX_TEST_DIR),
		materials, &names, &textures));
	ASSERT_EQ(materials.size(), 1u);
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "红材质");
	ASSERT_EQ(textures.size(), 1u);
	EXPECT_NE(textures[0], 0u);
	EXPECT_NE(materials[0], 0u);

	//绘制并比较空场景基线
	if (renderer.compute().readback_supported())
	{
		std::vector<uint8_t> baseline(pixel_bytes());
		ASSERT_TRUE(renderer.frame_render(baseline.data(), static_cast<uint32_t>(baseline.size())));
		ASSERT_TRUE(renderer.resource().mesh_draw_sections(mesh, nullptr, materials.data(),
			static_cast<uint32_t>(materials.size()), nullptr));
		std::vector<uint8_t> shown(pixel_bytes());
		ASSERT_TRUE(renderer.frame_render(shown.data(), static_cast<uint32_t>(shown.size())));
		EXPECT_GT(pixel_diff_count(baseline, shown), 100u);
	}

	//卸载
	renderer.resource().material_unload(materials[0]);
	renderer.resource().texture_unload(textures[0]);
	renderer.resource().mesh_unload(mesh);
}

//最小 ASCII FBX 文件：网格与材质按文件入口加载
TEST(Renderer_FBX_Static_Test, 文件入口加载网格与材质)
{
	directory_clean();
	write_text("tri.fbx", minimal_ascii_fbx());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(SilverEngine::fbx_mesh_load(renderer, std::string(FBX_TEST_DIR) + "tri.fbx", mesh));
	ASSERT_NE(mesh, 0u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);

	std::vector<SilverEngine::Material_Handle> materials;
	std::vector<std::string> names;
	std::vector<uint64_t> textures;
	ASSERT_TRUE(SilverEngine::fbx_material_load(renderer, std::string(FBX_TEST_DIR) + "tri.fbx",
		materials, &names, &textures));
	ASSERT_EQ(materials.size(), 1u);
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "Red");
	EXPECT_TRUE(textures.empty());

	//缺文件与空资产拒绝
	SilverEngine::Mesh_Handle missing = 99;
	EXPECT_FALSE(SilverEngine::fbx_mesh_load(renderer, std::string(FBX_TEST_DIR) + "missing.fbx", missing));
	EXPECT_EQ(missing, 0u);
	SilverEngine::Fbx_Asset empty;
	EXPECT_FALSE(SilverEngine::fbx_mesh_build(renderer, empty, missing));
	EXPECT_EQ(missing, 0u);
	//无材质资产：材质构建成功且输出为空
	std::vector<SilverEngine::Material_Handle> empty_materials;
	ASSERT_TRUE(SilverEngine::fbx_material_build(renderer, empty, std::string(FBX_TEST_DIR),
		empty_materials));
	EXPECT_TRUE(empty_materials.empty());

	renderer.resource().material_unload(materials[0]);
	renderer.resource().mesh_unload(mesh);
	directory_clean();
}

//场景清单分派：mesh / mtl 行引用 .fbx，装配后记录贴图并可整体卸载
TEST(Renderer_FBX_Static_Test, 清单分派FBX网格与材质)
{
	directory_clean();
	write_text("tri.fbx", minimal_ascii_fbx());
	write_text("scene.txt",
		"mesh model tri.fbx\n"
		"mtl mat tri.fbx\n"
		"place model mat 0 0 0 1 1 1\n");
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	SilverEngine::Asset_Scene scene;
	ASSERT_TRUE(SilverEngine::scene_bundle_load(renderer, scene, std::string(FBX_TEST_DIR) + "scene.txt"));
	EXPECT_EQ(scene.meshes.size(), 1u);
	EXPECT_EQ(scene.materials.size(), 1u);
	ASSERT_EQ(scene.objects.size(), 1u);
	EXPECT_EQ(scene.objects[0].mesh, scene.meshes[0]);
	ASSERT_EQ(scene.objects[0].materials.size(), 1u);
	EXPECT_EQ(scene.objects[0].materials[0], scene.materials[0]);

	//卸载清空
	SilverEngine::level_bridge_unload(renderer, scene);
	EXPECT_TRUE(scene.meshes.empty());
	EXPECT_TRUE(scene.materials.empty());
	EXPECT_TRUE(scene.textures.empty());
	EXPECT_TRUE(scene.objects.empty());
	directory_clean();
}
