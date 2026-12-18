//PMX 骨架转换测试（2026-12-18）：父链深度排序、父下标重映射、绑定局部平移与逆绑定矩阵
#include <gtest/gtest.h>

#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/pmx骨架转换.h"

namespace
{
	//三骨骼 PMX 资产（故意子在前、父在后：child → spine → root）
	SilverEngine::Pmx_Asset child_first_pmx(void)
	{
		SilverEngine::Pmx_Asset asset;
		//骨骼 0：child（父 1）
		SilverEngine::Pmx_Bone child;
		child.name = "child";
		child.parent = 1;
		child.position[0] = 0.0f;
		child.position[1] = 0.5f;
		child.position[2] = 0.0f;
		asset.bones.push_back(child);
		//骨骼 1：spine（父 2）
		SilverEngine::Pmx_Bone spine;
		spine.name = "spine";
		spine.parent = 2;
		spine.position[0] = 0.0f;
		spine.position[1] = 1.0f;
		spine.position[2] = 0.0f;
		asset.bones.push_back(spine);
		//骨骼 2：root（根）
		SilverEngine::Pmx_Bone root;
		root.name = "root";
		root.parent = -1;
		root.position[0] = 0.0f;
		root.position[1] = 0.0f;
		root.position[2] = 0.0f;
		asset.bones.push_back(root);
		return asset;
	}
}

//父链深度排序：root 排第 0、spine 第 1、child 第 2；父下标重映射且绑定局部平移正确
TEST(Pmx_Skeleton_Convert_Test, 骨骼排序与绑定姿态)
{
	const SilverEngine::Pmx_Asset asset = child_first_pmx();
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::pmx_skeleton_asset_build(asset, skeleton));
	ASSERT_EQ(skeleton.bone_count(), 3u);
	//root
	const SilverEngine::Skeleton_Bone* root = skeleton.bone_get(0);
	ASSERT_NE(root, nullptr);
	EXPECT_EQ(root->name, "root");
	EXPECT_EQ(root->parent, -1);
	EXPECT_FLOAT_EQ(root->bind_translation[1], 0.0f);
	//spine：父 root，局部平移 (0,1,0)
	const SilverEngine::Skeleton_Bone* spine = skeleton.bone_get(1);
	ASSERT_NE(spine, nullptr);
	EXPECT_EQ(spine->name, "spine");
	EXPECT_EQ(spine->parent, 0);
	EXPECT_FLOAT_EQ(spine->bind_translation[1], 1.0f);
	EXPECT_FLOAT_EQ(spine->inverse_bind[13], -1.0f);
	//child：父 spine，局部平移 (0,-0.5,0)
	const SilverEngine::Skeleton_Bone* child = skeleton.bone_get(2);
	ASSERT_NE(child, nullptr);
	EXPECT_EQ(child->name, "child");
	EXPECT_EQ(child->parent, 1);
	EXPECT_FLOAT_EQ(child->bind_translation[1], -0.5f);
	EXPECT_FLOAT_EQ(child->inverse_bind[13], -0.5f);
}

//空骨架与父下标越界拒绝并清空输出
TEST(Pmx_Skeleton_Convert_Test, 非法骨架拒绝)
{
	SilverEngine::Skeleton_Asset skeleton;
	SilverEngine::Pmx_Asset empty;
	EXPECT_FALSE(SilverEngine::pmx_skeleton_asset_build(empty, skeleton));
	EXPECT_FALSE(skeleton.valid());

	SilverEngine::Pmx_Asset bad = child_first_pmx();
	bad.bones[0].parent = 99;
	EXPECT_FALSE(SilverEngine::pmx_skeleton_asset_build(bad, skeleton));
	EXPECT_FALSE(skeleton.valid());
}
