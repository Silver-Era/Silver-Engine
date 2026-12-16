//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取模块内部辅助设施
#include "资产库内部.h"
//获取资产元数据（源路径解析）
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//已登记资产根清单
	std::vector<std::string> Asset_Library::asset_root_list(void) const
	{
		return roots;
	}

	//登记资产根
	bool Asset_Library::asset_root_add(const std::string& absolute_root)
	{
		//规范化绝对路径
		const string normalized = detail::path_to_string(
			detail::path_normalize(detail::string_to_path(absolute_root)));
		//空路径拒绝
		if (normalized.empty())
			return false;
		//重复登记拒绝（大小写与分隔符归一化后比较）
		const string key = detail::asset_path_key(normalized);
		for (const auto& root : roots)
		{
			if (detail::asset_path_key(root) == key)
				return false;
		}
		//登记
		roots.push_back(normalized);
		return true;
	}

	//移除资产根
	bool Asset_Library::asset_root_remove(const std::string& absolute_root)
	{
		//目标键
		const string key = detail::asset_path_key(absolute_root);
		//查找根
		const auto found = std::find_if(roots.begin(), roots.end(), [&key](const std::string& root)
		{
			return detail::asset_path_key(root) == key;
		});
		if (found == roots.end())
			return false;
		//记录根文本后移除
		const string root = *found;
		roots.erase(found);

		//移除该根下的登记项（按绝对路径前缀）
		const string root_prefix = detail::asset_path_key(root) + "/";
		for (auto iterator = assets.begin(); iterator != assets.end();)
		{
			//解析绝对路径并判断是否位于该根下
			const string absolute = asset_meta_source_resolve(iterator->second, root);
			if (detail::asset_path_key(absolute).rfind(root_prefix, 0) == 0)
			{
				path_index.erase(detail::asset_path_key(iterator->second.source));
				generations.erase(iterator->first);
				stale.erase(iterator->first);
				iterator = assets.erase(iterator);
			}
			else
				++iterator;
		}

		//反向依赖重建
		dependents.clear();
		for (const auto& entry : assets)
		{
			for (const auto& dependency : entry.second.dependencies)
			{
				if (assets.find(dependency) != assets.end())
					dependents[dependency].push_back(entry.first);
			}
		}
		return true;
	}

	//清空全部资产根与登记项
	void Asset_Library::asset_root_clear(void)
	{
		assets.clear();
		path_index.clear();
		dependents.clear();
		generations.clear();
		stale.clear();
		roots.clear();
	}

	//按标识取相对路径
	bool Asset_Library::asset_path_get(const Asset_Id& id, std::string& out) const
	{
		//查找标识
		const auto found = assets.find(id);
		if (found == assets.end())
			return false;
		//写出相对路径
		out = found->second.source;
		return true;
	}

	//按相对路径取标识
	bool Asset_Library::asset_id_get(const std::string& relative_path, Asset_Id& out) const
	{
		//路径键查找
		const auto found = path_index.find(detail::asset_path_key(relative_path));
		if (found == path_index.end())
			return false;
		//写出标识
		out = found->second;
		return true;
	}

	//按标识取元数据
	bool Asset_Library::asset_meta_get(const Asset_Id& id, Asset_Meta& out) const
	{
		//查找标识
		const auto found = assets.find(id);
		if (found == assets.end())
			return false;
		//写出元数据副本
		out = found->second;
		return true;
	}

	//按标识取类型
	bool Asset_Library::asset_type_get(const Asset_Id& id, Asset_Type& out) const
	{
		//查找标识
		const auto found = assets.find(id);
		if (found == assets.end())
			return false;
		//写出类型
		out = found->second.type;
		return true;
	}

	//按标识取代次
	uint64_t Asset_Library::asset_generation_get(const Asset_Id& id) const
	{
		//查找代次
		const auto found = generations.find(id);
		if (found == generations.end())
			return 0;
		return found->second;
	}

	//已登记资产数量
	uint32_t Asset_Library::asset_count(void) const
	{
		return static_cast<uint32_t>(assets.size());
	}
}
