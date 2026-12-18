//glTF 骨架转换测试（2026-12-18）：关节拓扑排序、父下标、逆绑定矩阵重排、非法输入拒绝
#include <gtest/gtest.h>

#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/gltf骨架转换.h"

namespace
{
	//两关节（子在前、父在后）glTF 蒙皮资产
	SilverEngine::Gltf_Asset two_joint_gltf(void)
	{
		SilverEngine::Gltf_Asset asset;
		SilverEngine::Gltf_Node root;
		root.name = "Root";
		root.children = { 1, 2 };
		asset.nodes.push_back(root);
		SilverEngine::Gltf_Node parent;
		parent.name = "Hips";
		parent.parent = 0;
		parent.translation[1] = 1.0f;
		asset.nodes.push_back(parent);
		SilverEngine::Gltf_Node child;
		child.name = "Spine";
		child.parent = 1;
		child.translation[1] = 0.5f;
		asset.nodes.push_back(child);

		SilverEngine::Gltf_Skin skin;
		//故意子在前、父在后
		skin.joints = { 2, 1 };
		skin.inverse_bind_matrices.assign(32, 0.0f);
		for (int matrix = 0; matrix < 2; ++matrix)
		{
			for (int component = 0; component < 16; ++component)
				skin.inverse_bind_matrices[matrix * 16 + component] = (component % 5 == 0) ? 1.0f : 0.0f;
			skin.inverse_bind_matrices[matrix * 16 + 12] = matrix == 0 ? -0.5f : -1.0f;
			skin.inverse_bind_matrices[matrix * 16 + 13] = matrix == 0 ? 0.5f : 0.0f;
		}
		asset.skins.push_back(skin);
		return asset;
	}
}

//关节拓扑排序：父先于子、父下标正确、逆绑定矩阵随排序重排
TEST(Gltf_Skeleton_Convert_Test, 关节排序与逆绑定重排)
{
	const SilverEngine::Gltf_Asset asset = two_joint_gltf();
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::gltf_skeleton_asset_build(asset, 0, skeleton));
	ASSERT_EQ(skeleton.bone_count(), 2u);
	//父关节 Hips 排在第 0 位
	const SilverEngine::Skeleton_Bone* hips = skeleton.bone_get(0);
	ASSERT_NE(hips, nullptr);
	EXPECT_EQ(hips->name, "Hips");
	EXPECT_EQ(hips->parent, -1);
	EXPECT_FLOAT_EQ(hips->bind_translation[1], 1.0f);
	//原 joints[1] = 节点 1 的逆绑定矩阵（平移 -1,0）
	EXPECT_FLOAT_EQ(hips->inverse_bind[12], -1.0f);
	//子关节 Spine 排在第 1 位，父下标 0，原 joints[0] 的逆绑定矩阵（平移 -0.5,+0.5）
	const SilverEngine::Skeleton_Bone* spine = skeleton.bone_get(1);
	ASSERT_NE(spine, nullptr);
	EXPECT_EQ(spine->name, "Spine");
	EXPECT_EQ(spine->parent, 0);
	EXPECT_FLOAT_EQ(spine->bind_translation[1], 0.5f);
	EXPECT_FLOAT_EQ(spine->inverse_bind[12], -0.5f);
	EXPECT_FLOAT_EQ(spine->inverse_bind[13], 0.5f);
}

//非法蒙皮：下标越界 / 空关节 / 关节节点越界均拒绝并清空
TEST(Gltf_Skeleton_Convert_Test, 非法蒙皮拒绝并清空)
{
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::gltf_skeleton_asset_build(two_joint_gltf(), 0, skeleton));
	EXPECT_TRUE(skeleton.valid());
	//蒙皮下标越界
	EXPECT_FALSE(SilverEngine::gltf_skeleton_asset_build(two_joint_gltf(), 3, skeleton));
	EXPECT_FALSE(skeleton.valid());
	//空关节
	SilverEngine::Gltf_Asset empty = two_joint_gltf();
	empty.skins[0].joints.clear();
	EXPECT_FALSE(SilverEngine::gltf_skeleton_asset_build(empty, 0, skeleton));
	EXPECT_FALSE(skeleton.valid());
	//关节节点越界
	SilverEngine::Gltf_Asset bad = two_joint_gltf();
	bad.skins[0].joints[0] = 99;
	EXPECT_FALSE(SilverEngine::gltf_skeleton_asset_build(bad, 0, skeleton));
	EXPECT_FALSE(skeleton.valid());
}
