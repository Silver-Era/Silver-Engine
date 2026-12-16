//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取模块内部辅助设施
#include "资产库内部.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//登记依赖
	bool Asset_Library::asset_dependency_add(const Asset_Id& id, const Asset_Id& dependency)
	{
		//两端均须已登记
		const auto found = assets.find(id);
		if (found == assets.end() || assets.find(dependency) == assets.end())
			return false;
		//已存在同向依赖
		const auto& dependencies = found->second.dependencies;
		if (std::find(dependencies.begin(), dependencies.end(), dependency) != dependencies.end())
			return false;
		//登记正向与反向依赖
		found->second.dependencies.push_back(dependency);
		dependents[dependency].push_back(id);
		return true;
	}

	//取直接依赖
	std::vector<Asset_Id> Asset_Library::asset_dependency_list(const Asset_Id& id) const
	{
		//未登记返回空
		const auto found = assets.find(id);
		if (found == assets.end())
			return {};
		return found->second.dependencies;
	}

	//取直接依赖方
	std::vector<Asset_Id> Asset_Library::asset_dependent_list(const Asset_Id& id) const
	{
		//未登记返回空
		const auto found = dependents.find(id);
		if (found == dependents.end())
			return {};
		return found->second;
	}

	//计算重载顺序
	std::vector<Asset_Id> Asset_Library::asset_reload_order_build(
		const std::vector<Asset_Id>& ids) const
	{
		//反向依赖闭包（保持发现顺序，保证结果可复现）
		unordered_set<Asset_Id> affected;
		vector<Asset_Id> discovered;
		vector<Asset_Id> queue = ids;
		for (size_t index = 0; index < queue.size(); ++index)
		{
			//只处理已登记标识
			if (assets.find(queue[index]) == assets.end())
				continue;
			//已纳入闭包
			if (!affected.insert(queue[index]).second)
				continue;
			//记录发现顺序
			discovered.push_back(queue[index]);
			//展开依赖方
			const auto found = dependents.find(queue[index]);
			if (found == dependents.end())
				continue;
			for (const auto& dependent : found->second)
				queue.push_back(dependent);
		}

		//拓扑排序状态（0 未访问 / 1 访问中 / 2 已完成）
		unordered_map<Asset_Id, uint8_t> state;
		vector<Asset_Id> order;
		//深度优先：先访问依赖者再写入自身
		std::function<void(const Asset_Id&)> visit = [&](const Asset_Id& id)
		{
			//闭包外标识忽略
			if (affected.find(id) == affected.end())
				return;
			//环上的回边直接忽略
			const uint8_t current = state[id];
			if (current != 0)
				return;
			state[id] = 1;
			//先处理依赖（被依赖者在前）
			const auto found = assets.find(id);
			if (found != assets.end())
			{
				for (const auto& dependency : found->second.dependencies)
					visit(dependency);
			}
			state[id] = 2;
			//写入顺序
			order.push_back(id);
		};
		//按发现顺序遍历，保证结果确定
		for (const auto& id : discovered)
			visit(id);
		return order;
	}

	//标记失效
	void Asset_Library::asset_stale_mark(const Asset_Id& id)
	{
		//仅登记项可标记
		if (assets.find(id) != assets.end())
			stale.insert(id);
	}

	//取出失效标记
	bool Asset_Library::asset_stale_take(const Asset_Id& id)
	{
		return stale.erase(id) > 0;
	}
}
