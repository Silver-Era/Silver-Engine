//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取 glTF 骨架转换声明
#include "../gltf骨架转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	namespace
	{
		//节点深度（根深度 0；用于父先于子排序）
		int node_depth_get(const Gltf_Asset& asset, int node_index, int limit)
		{
			int depth = 0;
			int current = node_index;
			while (current >= 0 && current < static_cast<int>(asset.nodes.size()) && depth <= limit)
			{
				const int parent = asset.nodes[static_cast<size_t>(current)].parent;
				if (parent < 0)
					break;
				current = parent;
				depth += 1;
			}
			return depth;
		}
	}

	//从 glTF 蒙皮构建骨架资产
	bool gltf_skeleton_asset_build(const Gltf_Asset& gltf_asset, int skin_index, Skeleton_Asset& receiver)
	{
		//先清空输出
		receiver = Skeleton_Asset{};
		//蒙皮下标越界
		if (skin_index < 0 || static_cast<size_t>(skin_index) >= gltf_asset.skins.size())
			return false;
		const Gltf_Skin& skin = gltf_asset.skins[static_cast<size_t>(skin_index)];
		if (skin.joints.empty())
			return false;
		//原关节下标 → 节点下标集合
		std::unordered_set<int> joint_set(skin.joints.begin(), skin.joints.end());
		const size_t joint_count = skin.joints.size();
		//按深度升序排序原关节下标
		vector<size_t> order(joint_count);
		for (size_t index = 0; index < joint_count; ++index)
			order[index] = index;
		std::sort(order.begin(), order.end(), [&](size_t left, size_t right)
		{
			const int left_depth = node_depth_get(gltf_asset, skin.joints[left], static_cast<int>(joint_count));
			const int right_depth = node_depth_get(gltf_asset, skin.joints[right], static_cast<int>(joint_count));
			if (left_depth != right_depth)
				return left_depth < right_depth;
			return left < right;
		});
		//原关节下标 → 新骨骼下标
		vector<int32_t> remap(joint_count, -1);
		for (size_t new_index = 0; new_index < joint_count; ++new_index)
			remap[order[new_index]] = static_cast<int32_t>(new_index);
		//逐关节构建骨骼
		vector<Skeleton_Bone> bones;
		bones.reserve(joint_count);
		std::unordered_set<string> used_names;
		for (size_t new_index = 0; new_index < joint_count; ++new_index)
		{
			const size_t old_index = order[new_index];
			const int node_index = skin.joints[old_index];
			if (node_index < 0 || static_cast<size_t>(node_index) >= gltf_asset.nodes.size())
				return false;
			const Gltf_Node& node = gltf_asset.nodes[static_cast<size_t>(node_index)];
			Skeleton_Bone bone;
			//骨骼名（空名兜底；重名追加序号）
			bone.name = node.name.empty() ? std::format("joint_{}", new_index) : node.name;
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
			//父关节（最近祖先关节）
			int parent_node = node.parent;
			while (parent_node >= 0 && parent_node < static_cast<int>(gltf_asset.nodes.size())
				&& joint_set.find(parent_node) == joint_set.end())
				parent_node = gltf_asset.nodes[static_cast<size_t>(parent_node)].parent;
			if (parent_node >= 0)
			{
				for (size_t old = 0; old < joint_count; ++old)
				{
					if (skin.joints[old] == parent_node)
					{
						bone.parent = remap[old];
						break;
					}
				}
			}
			//局部绑定 TRS
			for (size_t component = 0; component < 3; ++component)
			{
				bone.bind_translation[component] = node.translation[component];
				bone.bind_scale[component] = node.scale[component];
			}
			for (size_t component = 0; component < 4; ++component)
				bone.bind_rotation[component] = node.rotation[component];
			//逆绑定矩阵（列主序）
			if (skin.inverse_bind_matrices.size() == joint_count * 16u)
				for (size_t component = 0; component < 16; ++component)
					bone.inverse_bind[component] = skin.inverse_bind_matrices[old_index * 16u + component];
			bones.push_back(std::move(bone));
		}
		//复用骨骼表构建校验
		return Skeleton_Asset::build(std::move(bones), receiver);
	}
}
