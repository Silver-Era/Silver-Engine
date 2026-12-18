//蒙皮分段与形态目标测试（2026-12-18）：多材质蒙皮分段绘制、静态形态权重、形态动画轨道
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染fbx加载.h"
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

	//两图元（两材质）蒙皮资产
	SilverEngine::Fbx_Asset skinned_two_material_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		SilverEngine::Fbx_Bone root;
		root.name = "root";
		root.bind_rotation[3] = 1.0f;
		asset.bones.push_back(root);

		SilverEngine::Fbx_Mesh mesh;
		mesh.name = "Body";
		//左半屏红材质三角
		SilverEngine::Fbx_Primitive left;
		left.material = 0;
		left.bone_count = 1;
		//右半屏蓝材质三角
		SilverEngine::Fbx_Primitive right;
		right.material = 1;
		right.bone_count = 1;
		const float left_positions[3][3] = {
			{ -1.0f, -1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
		const float right_positions[3][3] = {
			{ 0.0f, -1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
		for (int index = 0; index < 3; ++index)
		{
			SilverEngine::Vertex lv{};
			SilverEngine::Skinned_Vertex ls{};
			SilverEngine::Vertex rv{};
			SilverEngine::Skinned_Vertex rs{};
			for (int c = 0; c < 3; ++c)
			{
				lv.position[c] = left_positions[index][c];
				ls.position[c] = left_positions[index][c];
				rv.position[c] = right_positions[index][c];
				rs.position[c] = right_positions[index][c];
				lv.normal[c] = rs.normal[c] = (c == 2) ? 1.0f : 0.0f;
				ls.normal[c] = lv.normal[c];
				rs.normal[c] = rv.normal[c];
			}
			left.data.vertices.push_back(lv);
			left.skinned_vertices.push_back(ls);
			right.data.vertices.push_back(rv);
			right.skinned_vertices.push_back(rs);
		}
		left.data.indices = { 0, 1, 2 };
		right.data.indices = { 0, 1, 2 };
		mesh.primitives.push_back(left);
		mesh.primitives.push_back(right);
		asset.meshes.push_back(mesh);

		SilverEngine::Fbx_Material red;
		red.name = "red";
		red.base_color[0] = 1.0f;
		red.base_color[1] = 0.0f;
		red.base_color[2] = 0.0f;
		asset.materials.push_back(red);
		SilverEngine::Fbx_Material blue;
		blue.name = "blue";
		blue.base_color[0] = 0.0f;
		blue.base_color[1] = 0.0f;
		blue.base_color[2] = 1.0f;
		asset.materials.push_back(blue);
		return asset;
	}

	//静态形态目标资产（单三角 ＋ 目标把首顶点沿 +X 移动 1）
	SilverEngine::Fbx_Asset morph_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		SilverEngine::Fbx_Mesh mesh;
		mesh.name = "Face";
		SilverEngine::Fbx_Primitive primitive;
		primitive.material = -1;
		primitive.data.vertices = {
			{ { -0.5f, -0.5f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 0.5f, -0.5f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
			{ { 0.0f, 0.5f, 0.0f }, { 0.5f, 1.0f }, { 0.0f, 0.0f, 1.0f } } };
		primitive.data.indices = { 0, 1, 2 };
		mesh.primitives.push_back(primitive);
		SilverEngine::Morph_Target target;
		target.name = "smile";
		SilverEngine::Morph_Delta delta;
		delta.vertex_index = 0;
		delta.position[0] = 1.0f;
		target.deltas.push_back(delta);
		mesh.morph_targets.push_back(target);
		asset.meshes.push_back(mesh);

		SilverEngine::Fbx_Animation animation;
		animation.name = "talk";
		animation.duration = 1.0f;
		SilverEngine::Fbx_Animation_Track track;
		track.bone = "smile";
		track.channel = SilverEngine::Fbx_Channel::Morph;
		SilverEngine::Fbx_Animation_Key first;
		first.time = 0.0f;
		track.keys.push_back(first);
		SilverEngine::Fbx_Animation_Key second;
		second.time = 1.0f;
		second.value[0] = 1.0f;
		track.keys.push_back(second);
		animation.tracks.push_back(track);
		asset.animations.push_back(animation);
		return asset;
	}
}

//蒙皮分段：两材质分段绘制与调色板偏移
TEST(Renderer_SkinMorph_Test, 蒙皮分段绘制)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(64, 64)));
	const uint32_t frame_bytes = pixel_bytes(64, 64);
	std::vector<uint8_t> baseline(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(baseline.data(), frame_bytes));

	const SilverEngine::Fbx_Asset asset = skinned_two_material_asset();
	SilverEngine::Mesh_Handle mesh = 0;
	bool skinned = false;
	uint32_t bone_count = 0;
	ASSERT_TRUE(SilverEngine::fbx_mesh_build(renderer, asset, mesh, &skinned, &bone_count));
	ASSERT_TRUE(skinned);
	EXPECT_EQ(bone_count, 1u);
	std::vector<SilverEngine::Material_Handle> materials;
	std::vector<std::string> names;
	ASSERT_TRUE(SilverEngine::fbx_material_build(renderer, asset, "", materials, &names));
	ASSERT_EQ(materials.size(), 2u);

	uint32_t offset = UINT32_MAX;
	ASSERT_TRUE(renderer.animation().actor_create(1, offset));
	ASSERT_TRUE(renderer.resource().mesh_draw_skinned_sections(mesh, nullptr, offset,
		materials.data(), static_cast<uint32_t>(materials.size())));
	std::vector<uint8_t> shown(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(shown.data(), frame_bytes));
	EXPECT_GT(diff_count(baseline, shown), 100u);
	//画面中同时存在红分量占优与蓝分量占优的像素（两材质分段均被绘制）
	uint32_t red_pixels = 0;
	uint32_t blue_pixels = 0;
	for (size_t index = 0; index < shown.size(); index += 4)
	{
		if (shown[index] > shown[index + 2] + 20)
			red_pixels += 1;
		if (shown[index + 2] > shown[index] + 20)
			blue_pixels += 1;
	}
	EXPECT_GT(red_pixels, 20u);
	EXPECT_GT(blue_pixels, 20u);

	renderer.animation().actor_destroy(offset);
	for (auto material : materials)
		renderer.resource().material_unload(material);
	renderer.resource().mesh_unload(mesh);
}

//形态目标：权重回写顶点缓冲改变绘制；形态动画轨道求值
TEST(Renderer_SkinMorph_Test, 形态权重与形态动画)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(64, 64)));
	const uint32_t frame_bytes = pixel_bytes(64, 64);
	std::vector<uint8_t> baseline(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(baseline.data(), frame_bytes));

	const SilverEngine::Fbx_Asset asset = morph_asset();
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(SilverEngine::fbx_mesh_build(renderer, asset, mesh));
	uint32_t morph_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_morph_count(mesh, &morph_count));
	EXPECT_EQ(morph_count, 1u);

	//零权重绘制
	const float zero_weight[1] = { 0.0f };
	ASSERT_TRUE(renderer.resource().mesh_morph_weights_set(mesh, zero_weight, 1));
	renderer.resource().material_bind_set(0);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	std::vector<uint8_t> base_frame(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(base_frame.data(), frame_bytes));
	EXPECT_GT(diff_count(baseline, base_frame), 50u);

	//形态动画轨道求值并驱动形态权重
	SilverEngine::Animation_Clip clip;
	ASSERT_TRUE(SilverEngine::fbx_animation_build(asset, 0, clip));
	std::vector<std::string> names;
	std::vector<float> weights;
	ASSERT_TRUE(SilverEngine::animation_clip_morph_weights_evaluate(clip, 0.5f, false, names, weights));
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "smile");
	ASSERT_EQ(weights.size(), 1u);
	EXPECT_NEAR(weights[0], 0.5f, 1e-4f);
	ASSERT_TRUE(renderer.resource().mesh_morph_weights_set(mesh, weights.data(),
		static_cast<uint32_t>(weights.size())));
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	std::vector<uint8_t> morphed_frame(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(morphed_frame.data(), frame_bytes));
	EXPECT_GT(diff_count(base_frame, morphed_frame), 50u);

	//非法权重（空指针 / 越界数量）拒绝
	EXPECT_FALSE(renderer.resource().mesh_morph_weights_set(mesh, nullptr, 1));
	EXPECT_FALSE(renderer.resource().mesh_morph_weights_set(mesh, zero_weight, 2));
	renderer.resource().mesh_unload(mesh);
}
