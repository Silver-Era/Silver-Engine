//渲染 FBX 蒙皮与动画测试：蒙皮网格构建、骨架转换、动画片段转换、调色板时间推进、上限与非法输入拒绝
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染fbx加载.h"
//单演员骨骼数上限
#include "Engine/EngineRenderer/src/render/Animation/动画数据.h"

using namespace byjy_render_test;

namespace
{
	//程序化蒙皮 FBX 资产（两根骨骼 ＋ 单三角蒙皮图元 ＋ 根平移动画）
	SilverEngine::Fbx_Asset skinned_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		//根骨骼：绑定平移 (0,0,0)，逆绑定单位阵
		SilverEngine::Fbx_Bone root;
		root.name = "root";
		root.parent = -1;
		root.bind_rotation[3] = 1.0f;
		asset.bones.push_back(root);
		//子骨骼：绑定平移 (0,1,0)，逆绑定平移 (0,-1,0)
		SilverEngine::Fbx_Bone child;
		child.name = "child";
		child.parent = 0;
		child.bind_translation[1] = 1.0f;
		child.bind_rotation[3] = 1.0f;
		child.inverse_bind[13] = -1.0f;
		asset.bones.push_back(child);

		//蒙皮图元（单三角，顶点同时写入静态与蒙皮两套）
		SilverEngine::Fbx_Mesh mesh;
		mesh.name = "Skinned";
		SilverEngine::Fbx_Primitive primitive;
		primitive.material = 0;
		primitive.bone_count = 2;
		const float positions[3][3] = {
			{ -0.5f, -0.4f, 0.0f },
			{ 0.5f, -0.4f, 0.0f },
			{ 0.0f, 0.4f, 0.0f } };
		for (size_t index = 0; index < 3; ++index)
		{
			SilverEngine::Vertex vertex{};
			SilverEngine::Skinned_Vertex skinned_vertex{};
			for (size_t component = 0; component < 3; ++component)
			{
				vertex.position[component] = positions[index][component];
				vertex.normal[component] = component == 2 ? 1.0f : 0.0f;
				skinned_vertex.position[component] = positions[index][component];
				skinned_vertex.normal[component] = component == 2 ? 1.0f : 0.0f;
			}
			vertex.uv[0] = 0.5f;
			vertex.uv[1] = 0.5f;
			skinned_vertex.uv[0] = 0.5f;
			skinned_vertex.uv[1] = 0.5f;
			//首个顶点绑子骨骼，其余绑根骨骼
			if (index == 0)
			{
				skinned_vertex.joint[0] = 1;
				skinned_vertex.weight[0] = 65535;
			}
			else
			{
				skinned_vertex.joint[0] = 0;
				skinned_vertex.weight[0] = 65535;
			}
			primitive.data.vertices.push_back(vertex);
			primitive.skinned_vertices.push_back(skinned_vertex);
		}
		primitive.data.indices = { 0, 1, 2 };
		mesh.primitives.push_back(primitive);
		asset.meshes.push_back(mesh);

		//根骨骼平移动画：0 秒 → (0,0,0)，1 秒 → (10,0,0)
		SilverEngine::Fbx_Animation animation;
		animation.name = "move";
		animation.duration = 1.0f;
		SilverEngine::Fbx_Animation_Track track;
		track.bone = "root";
		track.channel = SilverEngine::Fbx_Channel::Translation;
		SilverEngine::Fbx_Animation_Key first;
		first.time = 0.0f;
		track.keys.push_back(first);
		SilverEngine::Fbx_Animation_Key second;
		second.time = 1.0f;
		second.value[0] = 10.0f;
		track.keys.push_back(second);
		animation.tracks.push_back(track);
		asset.animations.push_back(animation);
		return asset;
	}
}

//蒙皮网格、骨架、动画片段构建与调色板时间推进
TEST(Renderer_FBX_SkinAnim_Test, 蒙皮构建与动画推进)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	const SilverEngine::Fbx_Asset asset = skinned_asset();

	//蒙皮网格
	SilverEngine::Mesh_Handle mesh = 0;
	bool skinned = false;
	uint32_t bone_count = 0;
	ASSERT_TRUE(SilverEngine::fbx_mesh_build(renderer, asset, mesh, &skinned, &bone_count));
	ASSERT_NE(mesh, 0u);
	EXPECT_TRUE(skinned);
	EXPECT_EQ(bone_count, 2u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);

	//骨架
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::fbx_skeleton_build(asset, skeleton));
	ASSERT_EQ(skeleton.bone_count(), 2u);
	EXPECT_EQ(skeleton.bone_get(0)->name, "root");
	EXPECT_EQ(skeleton.bone_get(1)->name, "child");
	EXPECT_EQ(skeleton.bone_get(1)->parent, 0);
	EXPECT_FLOAT_EQ(skeleton.bone_get(1)->inverse_bind[13], -1.0f);

	//动画片段
	SilverEngine::Animation_Clip clip;
	ASSERT_TRUE(SilverEngine::fbx_animation_build(asset, 0, clip));
	EXPECT_TRUE(SilverEngine::animation_clip_valid(clip));
	EXPECT_EQ(clip.name, "move");
	EXPECT_FLOAT_EQ(clip.duration, 1.0f);
	ASSERT_EQ(clip.tracks.size(), 1u);
	EXPECT_EQ(clip.tracks[0].bone, "root");
	EXPECT_EQ(clip.tracks[0].channel, SilverEngine::Animation_Channel::Translation);
	ASSERT_EQ(clip.tracks[0].keys.size(), 2u);
	EXPECT_FLOAT_EQ(clip.tracks[0].keys[1].value[0], 10.0f);

	//演员调色板推进：0 秒根平移 0，0.5 秒根平移 5
	std::shared_ptr<const SilverEngine::Skeleton_Asset> shared_skeleton =
		std::make_shared<SilverEngine::Skeleton_Asset>(skeleton);
	uint32_t offset = UINT32_MAX;
	ASSERT_TRUE(renderer.animation().actor_create(2, offset));
	ASSERT_TRUE(renderer.animation().actor_clip_write(offset, clip, shared_skeleton, 0.0f, false));
	float matrix[16] = {};
	ASSERT_TRUE(renderer.resource().animation_palette_readback(matrix, 1, offset));
	EXPECT_NEAR(matrix[12], 0.0f, 1e-4f);
	ASSERT_TRUE(renderer.animation().actor_clip_write(offset, clip, shared_skeleton, 0.5f, false));
	ASSERT_TRUE(renderer.resource().animation_palette_readback(matrix, 1, offset));
	EXPECT_NEAR(matrix[12], 5.0f, 1e-4f);
	//子骨骼调色板 = 根平移 5 ＋ 自身绑定平移 1 后乘逆绑定 -1 → 5
	ASSERT_TRUE(renderer.resource().animation_palette_readback(matrix, 1, offset + 1));
	EXPECT_NEAR(matrix[12], 5.0f, 1e-4f);
	EXPECT_NEAR(matrix[13], 0.0f, 1e-4f);
	ASSERT_TRUE(renderer.animation().actor_destroy(offset));

	renderer.resource().mesh_unload(mesh);
}

//非法输入与上限：动画下标越界、关键帧时间乱序、骨骼数超上限均拒绝并清空
TEST(Renderer_FBX_SkinAnim_Test, 非法动画与骨骼上限拒绝)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	//动画下标越界
	const SilverEngine::Fbx_Asset asset = skinned_asset();
	SilverEngine::Animation_Clip clip;
	EXPECT_FALSE(SilverEngine::fbx_animation_build(asset, 5, clip));
	EXPECT_TRUE(clip.tracks.empty());

	//关键帧时间乱序：整体拒绝
	SilverEngine::Fbx_Asset broken = skinned_asset();
	broken.animations[0].tracks[0].keys[1].time = 0.0f;
	EXPECT_FALSE(SilverEngine::fbx_animation_build(broken, 0, clip));
	EXPECT_TRUE(clip.tracks.empty());

	//骨骼数超单演员上限
	SilverEngine::Fbx_Asset oversized;
	oversized.bones.resize(SilverEngine::ANIMATION_ACTOR_BONES_MAX + 1);
	for (size_t index = 0; index < oversized.bones.size(); ++index)
	{
		oversized.bones[index].name = "b" + std::to_string(index);
		oversized.bones[index].parent = index == 0 ? -1 : static_cast<int32_t>(index - 1);
		oversized.bones[index].bind_rotation[3] = 1.0f;
	}
	SilverEngine::Skeleton_Asset skeleton;
	EXPECT_FALSE(SilverEngine::fbx_skeleton_build(oversized, skeleton));
	EXPECT_FALSE(skeleton.valid());
	EXPECT_EQ(skeleton.bone_count(), 0u);

	//骨架构建成功但无网格 / 动画时网格构建拒绝
	SilverEngine::Mesh_Handle mesh = 99;
	EXPECT_FALSE(SilverEngine::fbx_mesh_build(renderer, oversized, mesh));
	EXPECT_EQ(mesh, 0u);
}
