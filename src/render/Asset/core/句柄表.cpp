//获取句柄表声明
#include "src/render/Asset/句柄表.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//写入记录
	bool Asset_Handle_Table::asset_record_set(const Asset_Id& id, const Asset_Record& record)
	{
		//保留原代次（首次登记为 0）
		Asset_Record stored = record;
		const auto found = records.find(id);
		if (found != records.end())
			stored.generation = found->second.generation;
		else
			stored.generation = 0;
		//标记有效并写入
		stored.valid = true;
		records[id] = stored;
		return true;
	}

	//原样写入记录（含代次）
	bool Asset_Handle_Table::asset_record_write(const Asset_Id& id, const Asset_Record& record)
	{
		records[id] = record;
		return true;
	}

	//读取记录
	bool Asset_Handle_Table::asset_record_get(const Asset_Id& id, Asset_Record& out) const
	{
		//查找标识
		const auto found = records.find(id);
		if (found == records.end())
			return false;
		//写出副本
		out = found->second;
		return out.valid;
	}

	//移除记录
	bool Asset_Handle_Table::asset_record_remove(const Asset_Id& id)
	{
		return records.erase(id) > 0;
	}

	//取代次
	uint64_t Asset_Handle_Table::asset_generation_get(const Asset_Id& id) const
	{
		const auto found = records.find(id);
		if (found == records.end())
			return 0;
		return found->second.generation;
	}

	//取句柄
	uint64_t Asset_Handle_Table::asset_handle_get(const Asset_Id& id) const
	{
		const auto found = records.find(id);
		if (found == records.end())
			return 0;
		return found->second.handle;
	}

	//全部标识
	std::vector<Asset_Id> Asset_Handle_Table::asset_record_ids(void) const
	{
		std::vector<Asset_Id> ids;
		ids.reserve(records.size());
		for (const auto& entry : records)
			ids.push_back(entry.first);
		return ids;
	}

	//记录数量
	uint32_t Asset_Handle_Table::asset_record_count(void) const
	{
		return static_cast<uint32_t>(records.size());
	}

	//清空
	void Asset_Handle_Table::asset_record_clear(void)
	{
		records.clear();
	}
}
