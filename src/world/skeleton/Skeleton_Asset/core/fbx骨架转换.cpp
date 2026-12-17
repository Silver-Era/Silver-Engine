//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取 FBX 骨架转换声明
#include "../fbx骨架转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//从 FBX 骨架段构建骨架资产
	bool fbx_skeleton_asset_build(const Fbx_Asset& fbx_asset, Skeleton_Asset& receiver)
	{
		//先清空输出
		receiver = Skeleton_Asset{};
		//空骨架拒绝
		if (fbx_asset.bones.empty())
			return false;
		//逐骨骼复制
		vector<Skeleton_Bone> bones;
		bones.reserve(fbx_asset.bones.size());
		for (const Fbx_Bone& source : fbx_asset.bones)
		{
			Skeleton_Bone bone;
			bone.name = source.name;
			bone.parent = source.parent;
			//绑定局部平移 / 缩放
			for (size_t component = 0; component < 3; ++component)
			{
				bone.bind_translation[component] = source.bind_translation[component];
				bone.bind_scale[component] = source.bind_scale[component];
			}
			//绑定局部旋转（xyzw）
			for (size_t component = 0; component < 4; ++component)
				bone.bind_rotation[component] = source.bind_rotation[component];
			//逆绑定矩阵（列主序）
			for (size_t component = 0; component < 16; ++component)
				bone.inverse_bind[component] = source.inverse_bind[component];
			bones.push_back(std::move(bone));
		}
		//复用骨骼表构建校验（父先于子、名称非空唯一）
		return Skeleton_Asset::build(std::move(bones), receiver);
	}
}
