//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取 PMX 骨架转换声明
#include "../pmx骨架转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	namespace
	{
		//骨骼深度（根深度 0；用于父先于子排序）
		int bone_depth_get(const Pmx_Asset& asset, int bone_index, int limit)
		{
			int depth = 0;
			int current = bone_index;
			while (current >= 0 && current < static_cast<int>(asset.bones.size()) && depth <= limit)
			{
				const int parent = asset.bones[static_cast<size_t>(current)].parent;
				if (parent < 0)
					break;
				current = parent;
				depth += 1;
			}
			return depth;
		}
	}

	//从 PMX 骨骼表构建骨架资产
	bool pmx_skeleton_asset_build(const Pmx_Asset& pmx_asset, Skeleton_Asset& receiver)
	{
		//先清空输出
		receiver = Skeleton_Asset{};
		//空骨架
		const size_t bone_count = pmx_asset.bones.size();
		if (bone_count == 0)
			return false;
		//按深度升序排序原骨骼下标（同深度保持原序）
		vector<size_t> order(bone_count);
		for (size_t index = 0; index < bone_count; ++index)
			order[index] = index;
		std::sort(order.begin(), order.end(), [&](size_t left, size_t right)
		{
			const int left_depth = bone_depth_get(pmx_asset, static_cast<int>(left), static_cast<int>(bone_count));
			const int right_depth = bone_depth_get(pmx_asset, static_cast<int>(right), static_cast<int>(bone_count));
			if (left_depth != right_depth)
				return left_depth < right_depth;
			return left < right;
		});
		//原骨骼下标 → 新骨骼下标
		vector<int32_t> remap(bone_count, -1);
		for (size_t new_index = 0; new_index < bone_count; ++new_index)
			remap[order[new_index]] = static_cast<int32_t>(new_index);
		//逐骨骼构建
		vector<Skeleton_Bone> bones;
		bones.reserve(bone_count);
		unordered_set<string> used_names;
		for (size_t new_index = 0; new_index < bone_count; ++new_index)
		{
			const size_t old_index = order[new_index];
			const Pmx_Bone& source = pmx_asset.bones[old_index];
			Skeleton_Bone bone;
			//骨骼名（空名兜底；重名追加序号）
			bone.name = source.name.empty() ? std::format("bone_{}", new_index) : source.name;
			if (!used_names.insert(bone.name).second)
			{
				const string base = bone.name;
				uint32_t suffix = 1;
				do
				{
					bone.name = std::format("{}_{}", base, suffix);
					suffix += 1;
				} while (!used_names.insert(bone.name).second);
			}
			//父骨骼（越界拒绝；重映射后的下标）
			if (source.parent < -1
				|| (source.parent >= 0 && static_cast<size_t>(source.parent) >= bone_count))
				return false;
			if (source.parent >= 0)
				bone.parent = remap[static_cast<size_t>(source.parent)];
			//绑定局部平移（本骨骼位置 − 父骨骼位置）
			for (size_t component = 0; component < 3; ++component)
			{
				const float parent_position = bone.parent >= 0
					? pmx_asset.bones[static_cast<size_t>(source.parent)].position[component]
					: 0.0f;
				bone.bind_translation[component] = source.position[component] - parent_position;
			}
			//逆绑定矩阵（绑定世界变换为纯平移，逆矩阵平移取负）
			bone.inverse_bind[12] = -source.position[0];
			bone.inverse_bind[13] = -source.position[1];
			bone.inverse_bind[14] = -source.position[2];
			bones.push_back(std::move(bone));
		}
		//复用骨骼表构建校验
		return Skeleton_Asset::build(std::move(bones), receiver);
	}
}
