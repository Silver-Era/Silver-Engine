#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//获取资产标识与类型
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取渲染资源句柄类型
#include "Engine/EngineRenderer/src/render/Renderer/渲染器类型.h"
//获取动画片段
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"

/*
资产句柄表（资产导入及管理系统 · 一期）
记录「资产标识 → 资源句柄 / 动画片段 / 代次」，供热重载后调用方重新取用。
代次口径：登记时为 0，每次重建成功 +1；调用方据代次决定是否重新取句柄。
*/
namespace SilverEngine
{
	//资产记录
	struct Asset_Record
	{
		//资产类型
		Asset_Type type = Asset_Type::Mesh;
		//相对路径（重建用）
		std::string path;
		//主资源句柄（网格 / 纹理 / 材质首句柄；动画为 0）
		uint64_t handle = 0;
		//材质句柄集合（仅材质类型）
		std::vector<Material_Handle> materials;
		//动画片段（仅动画类型）
		std::shared_ptr<Animation_Clip> clip;
		//资源代次
		uint64_t generation = 0;
		//记录是否有效
		bool valid = false;
	};

	//资产句柄表
	class Asset_Handle_Table
	{
	public:
		//写入记录（已存在则覆盖，保留原代次）
		bool asset_record_set(const Asset_Id& id, const Asset_Record& record);
		//原样写入记录（含代次；供热重载递增代次使用）
		bool asset_record_write(const Asset_Id& id, const Asset_Record& record);
		//读取记录
		bool asset_record_get(const Asset_Id& id, Asset_Record& out) const;
		//移除记录
		bool asset_record_remove(const Asset_Id& id);
		//取代次（未登记返回 0）
		uint64_t asset_generation_get(const Asset_Id& id) const;
		//取句柄（未登记返回 0）
		uint64_t asset_handle_get(const Asset_Id& id) const;
		//全部标识
		std::vector<Asset_Id> asset_record_ids(void) const;
		//记录数量
		uint32_t asset_record_count(void) const;
		//清空
		void asset_record_clear(void);
	private:
		//标识 → 记录
		std::unordered_map<Asset_Id, Asset_Record> records;
	};
}
