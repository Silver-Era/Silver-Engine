//FBX 骨架转换测试：骨骼字段复制、父下标与逆绑定矩阵、非法输入拒绝并清空
#include <gtest/gtest.h>

//获取 FBX 骨架转换入口
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/fbx骨架转换.h"

namespace
{
	//构造两根骨骼的 FBX 骨架段（root → child）
	SilverEngine::Fbx_Asset two_bone_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		SilverEngine::Fbx_Bone root;
		root.name = "root";
		root.parent = -1;
		root.bind_translation[0] = 1.0f;
		root.bind_translation[1] = 2.0f;
		root.bind_translation[2] = 3.0f;
		root.bind_rotation[3] = 1.0f;
		root.bind_scale[0] = 1.0f;
		root.bind_scale[1] = 1.0f;
		root.bind_scale[2] = 1.0f;
		const float root_inverse[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -1, -2, -3, 1 };
		for (size_t index = 0; index < 16; ++index)
			root.inverse_bind[index] = root_inverse[index];
		asset.bones.push_back(root);

		SilverEngine::Fbx_Bone child;
		child.name = "child";
		child.parent = 0;
		child.bind_translation[1] = 1.0f;
		child.bind_rotation[3] = 1.0f;
		const float child_inverse[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1 };
		for (size_t index = 0; index < 16; ++index)
			child.inverse_bind[index] = child_inverse[index];
		asset.bones.push_back(child);
		return asset;
	}
}

//合法骨架：名称 / 父下标 / 局部变换 / 逆绑定矩阵逐字段复制
TEST(Fbx_Skeleton_Convert_Test, 骨骼字段复制)
{
	const SilverEngine::Fbx_Asset asset = two_bone_asset();
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::fbx_skeleton_asset_build(asset, skeleton));
	ASSERT_EQ(skeleton.bone_count(), 2u);
	EXPECT_EQ(skeleton.bound_bone_count_get(), 0u);

	const SilverEngine::Skeleton_Bone* root = skeleton.bone_get(0);
	ASSERT_NE(root, nullptr);
	EXPECT_EQ(root->name, "root");
	EXPECT_EQ(root->parent, -1);
	EXPECT_FLOAT_EQ(root->bind_translation[0], 1.0f);
	EXPECT_FLOAT_EQ(root->bind_translation[1], 2.0f);
	EXPECT_FLOAT_EQ(root->bind_translation[2], 3.0f);
	EXPECT_FLOAT_EQ(root->bind_rotation[3], 1.0f);
	EXPECT_FLOAT_EQ(root->inverse_bind[12], -1.0f);
	EXPECT_FLOAT_EQ(root->inverse_bind[13], -2.0f);
	EXPECT_FLOAT_EQ(root->inverse_bind[14], -3.0f);
	EXPECT_FALSE(root->part.bound());

	const SilverEngine::Skeleton_Bone* child = skeleton.bone_get(1);
	ASSERT_NE(child, nullptr);
	EXPECT_EQ(child->name, "child");
	EXPECT_EQ(child->parent, 0);
	EXPECT_FLOAT_EQ(child->bind_translation[1], 1.0f);
	EXPECT_FLOAT_EQ(child->inverse_bind[13], -1.0f);
	EXPECT_EQ(skeleton.bone_seek("child"), 1);
	EXPECT_EQ(skeleton.bone_seek("missing"), -1);
}

//非法输入：空骨架 / 父下标越界 / 重名 / 空名均拒绝并清空输出
TEST(Fbx_Skeleton_Convert_Test, 非法骨架拒绝并清空)
{
	//先构造有效结果，验证失败清空
	const SilverEngine::Fbx_Asset valid = two_bone_asset();
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::fbx_skeleton_asset_build(valid, skeleton));
	EXPECT_TRUE(skeleton.valid());

	//空骨架
	SilverEngine::Fbx_Asset empty;
	EXPECT_FALSE(SilverEngine::fbx_skeleton_asset_build(empty, skeleton));
	EXPECT_FALSE(skeleton.valid());
	EXPECT_EQ(skeleton.bone_count(), 0u);

	//父下标越界（子指向自身）
	SilverEngine::Fbx_Asset bad_parent = two_bone_asset();
	bad_parent.bones[1].parent = 1;
	EXPECT_FALSE(SilverEngine::fbx_skeleton_asset_build(bad_parent, skeleton));
	EXPECT_FALSE(skeleton.valid());

	//重名
	SilverEngine::Fbx_Asset duplicate = two_bone_asset();
	duplicate.bones[1].name = "root";
	EXPECT_FALSE(SilverEngine::fbx_skeleton_asset_build(duplicate, skeleton));
	EXPECT_FALSE(skeleton.valid());

	//空名
	SilverEngine::Fbx_Asset unnamed = two_bone_asset();
	unnamed.bones[0].name.clear();
	EXPECT_FALSE(SilverEngine::fbx_skeleton_asset_build(unnamed, skeleton));
	EXPECT_FALSE(skeleton.valid());
}
