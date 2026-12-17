//渲染 glTF / GLB 静态测试：节点世界变换烘焙、分段网格、PBR 材质与内嵌图像、非法输入拒绝
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染gltf加载.h"

using namespace byjy_render_test;

namespace
{
	//构造 2×2 纯蓝 BMP 字节（作为内嵌图像）
	std::vector<uint8_t> bmp_2x2_blue(void)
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
				bytes[54 + row * row_bytes + column * 3 + 0] = 255;
		return bytes;
	}

	//程序化 glTF 静态资产：节点平移 (1,0,0) ＋ 覆盖视口的四边形 ＋ 带内嵌基础色贴图的材质
	SilverEngine::Gltf_Asset static_gltf_asset(void)
	{
		SilverEngine::Gltf_Asset asset;
		//根节点：平移 (1,0,0)
		SilverEngine::Gltf_Node root;
		root.name = "Root";
		root.children.push_back(1);
		root.matrix[12] = 1.0f;
		asset.nodes.push_back(root);
		//子节点：引用网格
		SilverEngine::Gltf_Node child;
		child.name = "Child";
		child.parent = 0;
		child.mesh = 0;
		asset.nodes.push_back(child);

		//网格：一个四边形图元
		SilverEngine::Gltf_Mesh mesh;
		mesh.name = "Quad";
		SilverEngine::Gltf_Primitive primitive;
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

		//内嵌图像 ＋ 纹理
		SilverEngine::Gltf_Image image;
		image.name = "base";
		image.mime_type = "image/bmp";
		image.embedded_bytes = bmp_2x2_blue();
		asset.images.push_back(image);
		SilverEngine::Gltf_Texture texture;
		texture.source = 0;
		asset.textures.push_back(texture);

		//材质
		SilverEngine::Gltf_Material material;
		material.name = "蓝材质";
		material.base_color[0] = 1.0f;
		material.base_color[1] = 1.0f;
		material.base_color[2] = 1.0f;
		material.base_color[3] = 1.0f;
		material.metallic = 0.3f;
		material.roughness = 0.5f;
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

//程序化 glTF 资产：节点世界变换烘焙、分段网格、材质与内嵌贴图创建、可绘制
TEST(Renderer_GLB_Test, 程序化静态装配与绘制)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	const SilverEngine::Gltf_Asset asset = static_gltf_asset();
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(SilverEngine::gltf_mesh_build(renderer, asset, mesh));
	ASSERT_NE(mesh, 0u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 4u);
	EXPECT_EQ(index_count, 6u);
	//世界变换烘焙：四边形 X 范围由 [-1, 1] 平移到 [0, 2]
	float bounds_min[3] = {};
	float bounds_max[3] = {};
	ASSERT_TRUE(renderer.resource().mesh_bounds(mesh, bounds_min, bounds_max));
	EXPECT_NEAR(bounds_min[0], 0.0f, 1e-5f);
	EXPECT_NEAR(bounds_max[0], 2.0f, 1e-5f);
	EXPECT_NEAR(bounds_min[1], -1.0f, 1e-5f);
	EXPECT_NEAR(bounds_max[1], 1.0f, 1e-5f);

	//材质与内嵌贴图
	std::vector<SilverEngine::Material_Handle> materials;
	std::vector<std::string> names;
	std::vector<uint64_t> textures;
	ASSERT_TRUE(SilverEngine::gltf_material_build(renderer, asset, "out/", materials, &names, &textures));
	ASSERT_EQ(materials.size(), 1u);
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "蓝材质");
	ASSERT_EQ(textures.size(), 1u);
	EXPECT_NE(textures[0], 0u);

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

	renderer.resource().material_unload(materials[0]);
	renderer.resource().texture_unload(textures[0]);
	renderer.resource().mesh_unload(mesh);
}

//空资产与缺文件：拒绝并清空输出；无材质资产材质构建成功且输出为空
TEST(Renderer_GLB_Test, 空资产与缺文件拒绝)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	SilverEngine::Mesh_Handle mesh = 99;
	SilverEngine::Gltf_Asset empty;
	EXPECT_FALSE(SilverEngine::gltf_mesh_build(renderer, empty, mesh));
	EXPECT_EQ(mesh, 0u);
	mesh = 99;
	EXPECT_FALSE(SilverEngine::gltf_mesh_load(renderer, "out/gltf_render_test/不存在.glb", mesh));
	EXPECT_EQ(mesh, 0u);

	std::vector<SilverEngine::Material_Handle> materials;
	ASSERT_TRUE(SilverEngine::gltf_material_build(renderer, empty, "out/", materials));
	EXPECT_TRUE(materials.empty());

	//节点环检测：父子互指拒绝
	SilverEngine::Gltf_Asset cyclic;
	SilverEngine::Gltf_Node first;
	first.parent = 1;
	first.mesh = 0;
	SilverEngine::Gltf_Node second;
	second.parent = 0;
	cyclic.nodes.push_back(first);
	cyclic.nodes.push_back(second);
	SilverEngine::Gltf_Mesh gltf_mesh;
	SilverEngine::Gltf_Primitive primitive;
	primitive.data.vertices = {
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
		{ { 1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
		{ { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f } } };
	primitive.data.indices = { 0, 1, 2 };
	gltf_mesh.primitives.push_back(primitive);
	cyclic.meshes.push_back(gltf_mesh);
	mesh = 99;
	EXPECT_FALSE(SilverEngine::gltf_mesh_build(renderer, cyclic, mesh));
	EXPECT_EQ(mesh, 0u);
}
