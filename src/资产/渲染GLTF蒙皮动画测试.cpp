//渲染 glTF 蒙皮 / 动画 / 形态目标测试（2026-12-18）
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染gltf加载.h"
#include "Engine/EngineRenderer/src/render/Animation/动画应用.h"

using namespace byjy_render_test;

namespace
{
	uint32_t diff_count(const std::vector<uint8_t>& left, const std::vector<uint8_t>& right)
	{
		if (left.size() != right.size())
			return 0;
		uint32_t count = 0;
		for (size_t i = 0; i < left.size(); i += 4)
			if (left[i] != right[i] || left[i + 1] != right[i + 1] || left[i + 2] != right[i + 2])
				count += 1;
		return count;
	}

	//程序化 glTF 蒙皮 ＋ 形态目标 ＋ 动画资产
	SilverEngine::Gltf_Asset skinned_gltf_asset(void)
	{
		SilverEngine::Gltf_Asset asset;
		//节点 0：根
		SilverEngine::Gltf_Node root;
		root.name = "Root";
		root.children = { 1, 2, 3 };
		asset.nodes.push_back(root);
		//节点 1：关节 A
		SilverEngine::Gltf_Node joint_a;
		joint_a.name = "JointA";
		joint_a.parent = 0;
		asset.nodes.push_back(joint_a);
		//节点 2：关节 B（平移 (1,0,0)）
		SilverEngine::Gltf_Node joint_b;
		joint_b.name = "JointB";
		joint_b.parent = 0;
		joint_b.translation[0] = 1.0f;
		joint_b.matrix[12] = 1.0f;
		asset.nodes.push_back(joint_b);
		//节点 3：蒙皮网格节点
		SilverEngine::Gltf_Node mesh_node;
		mesh_node.name = "MeshNode";
		mesh_node.parent = 0;
		mesh_node.mesh = 0;
		mesh_node.skin = 0;
		asset.nodes.push_back(mesh_node);

		//蒙皮：关节 [1, 2]；逆绑定：A 单位阵、B 平移 (-1,0,0)
		SilverEngine::Gltf_Skin skin;
		skin.name = "Skin";
		skin.joints = { 1, 2 };
		skin.inverse_bind_matrices.resize(32, 0.0f);
		for (int index = 0; index < 16; ++index)
			skin.inverse_bind_matrices[index] = (index % 5 == 0) ? 1.0f : 0.0f;
		for (int index = 0; index < 16; ++index)
			skin.inverse_bind_matrices[16 + index] = (index % 5 == 0) ? 1.0f : 0.0f;
		skin.inverse_bind_matrices[16 + 12] = -1.0f;
		asset.skins.push_back(skin);

		//图元：单三角，顶点全绑关节 0，带一个形态目标
		SilverEngine::Gltf_Mesh mesh;
		mesh.name = "Body";
		SilverEngine::Gltf_Primitive primitive;
		primitive.material = 0;
		primitive.data.vertices = {
			{ { -0.8f, -0.8f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 0.8f, -0.8f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 0.0f, 0.8f, 0.0f }, { 0.5f, 1.0f }, { 0.0f, 0.0f, 1.0f } } };
		primitive.data.indices = { 0, 1, 2 };
		primitive.skin_joints.resize(12, 0);
		primitive.skin_weights.resize(12, 0.0f);
		for (size_t vertex = 0; vertex < 3; ++vertex)
			primitive.skin_weights[vertex * 4] = 1.0f;
		SilverEngine::Morph_Target morph;
		morph.name = "morph_0";
		SilverEngine::Morph_Delta delta;
		delta.vertex_index = 0;
		delta.position[0] = -0.5f;
		morph.deltas.push_back(delta);
		primitive.morph_targets.push_back(morph);
		mesh.primitives.push_back(primitive);
		asset.meshes.push_back(mesh);

		//动画：JointA 平移 0→(2,0,0)，MeshNode 形态权重 0→1
		SilverEngine::Gltf_Animation animation;
		animation.name = "Move";
		SilverEngine::Gltf_Animation_Channel translation;
		translation.node = 1;
		translation.path = SilverEngine::Gltf_Animation_Path::Translation;
		translation.value_stride = 4;
		translation.times = { 0.0f, 1.0f };
		translation.values = { 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f };
		animation.channels.push_back(translation);
		SilverEngine::Gltf_Animation_Channel weights;
		weights.node = 3;
		weights.path = SilverEngine::Gltf_Animation_Path::Weights;
		weights.value_stride = 1;
		weights.times = { 0.0f, 1.0f };
		weights.values = { 0.0f, 1.0f };
		animation.channels.push_back(weights);
		asset.animations.push_back(animation);
		return asset;
	}
}

//glTF 蒙皮网格 / 骨架 / 动画 / 形态目标转换与绘制
TEST(Renderer_GLTF_SkinAnim_Test, 蒙皮动画与形态目标)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(64, 64)));
	const uint32_t frame_bytes = pixel_bytes(64, 64);
	std::vector<uint8_t> baseline(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(baseline.data(), frame_bytes));

	const SilverEngine::Gltf_Asset asset = skinned_gltf_asset();
	//网格
	SilverEngine::Mesh_Handle mesh = 0;
	bool skinned = false;
	uint32_t bone_count = 0;
	ASSERT_TRUE(SilverEngine::gltf_mesh_build(renderer, asset, mesh, &skinned, &bone_count));
	ASSERT_NE(mesh, 0u);
	EXPECT_TRUE(skinned);
	EXPECT_EQ(bone_count, 2u);
	uint32_t morph_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_morph_count(mesh, &morph_count));
	EXPECT_EQ(morph_count, 1u);

	//骨架（父先于子：Root 不是关节，两关节父下标均为 -1）
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::gltf_skeleton_build(asset, 0, skeleton));
	ASSERT_EQ(skeleton.bone_count(), 2u);
	EXPECT_EQ(skeleton.bone_get(0)->name, "JointA");
	EXPECT_EQ(skeleton.bone_get(1)->name, "JointB");
	EXPECT_EQ(skeleton.bone_get(1)->parent, -1);
	EXPECT_FLOAT_EQ(skeleton.bone_get(1)->inverse_bind[12], -1.0f);

	//动画片段
	SilverEngine::Animation_Clip clip;
	ASSERT_TRUE(SilverEngine::gltf_animation_build(asset, 0, clip));
	EXPECT_TRUE(SilverEngine::animation_clip_valid(clip));
	EXPECT_EQ(clip.name, "Move");
	EXPECT_FLOAT_EQ(clip.duration, 1.0f);
	ASSERT_EQ(clip.tracks.size(), 2u);
	std::vector<std::string> names;
	std::vector<float> weights;
	ASSERT_TRUE(SilverEngine::animation_clip_morph_weights_evaluate(clip, 0.5f, false, names, weights));
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "MeshNode/morph_0");
	ASSERT_EQ(weights.size(), 1u);
	EXPECT_NEAR(weights[0], 0.5f, 1e-4f);

	//绘制：创建材质、演员调色板并推进平移 + 形态权重
	SilverEngine::Material_Data material_data;
	material_data.tint_override = true;
	material_data.tint[0] = 1.0f;
	material_data.tint[1] = 0.2f;
	material_data.tint[2] = 0.2f;
	material_data.tint[3] = 1.0f;
	SilverEngine::Material_Handle material = 0;
	ASSERT_TRUE(renderer.resource().material_load(material, material_data));
	auto shared_skeleton = std::make_shared<SilverEngine::Skeleton_Asset>(skeleton);
	uint32_t offset = UINT32_MAX;
	ASSERT_TRUE(renderer.animation().actor_create(skeleton.bone_count(), offset));
	ASSERT_TRUE(renderer.animation().actor_clip_write(offset, clip, shared_skeleton, 0.5f, false));
	//调色板 JointA 平移应为 1
	float matrix[16] = {};
	ASSERT_TRUE(renderer.resource().animation_palette_readback(matrix, 1, offset));
	EXPECT_NEAR(matrix[12], 1.0f, 1e-4f);
	ASSERT_TRUE(renderer.resource().mesh_morph_weights_set(mesh, weights.data(), 1));
	ASSERT_TRUE(renderer.resource().mesh_draw_skinned_sections(mesh, nullptr, offset, &material, 1));
	std::vector<uint8_t> shown(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(shown.data(), frame_bytes));
	EXPECT_GT(diff_count(baseline, shown), 100u);

	//非法蒙皮下标拒绝
	SilverEngine::Skeleton_Asset bad;
	EXPECT_FALSE(SilverEngine::gltf_skeleton_build(asset, 9, bad));
	EXPECT_FALSE(bad.valid());

	renderer.animation().actor_destroy(offset);
	renderer.resource().material_unload(material);
	renderer.resource().mesh_unload(mesh);
}
