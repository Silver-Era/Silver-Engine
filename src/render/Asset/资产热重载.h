#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//获取渲染器门面
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
//获取资产库（依赖顺序与路径查询）
#include "Engine/EngineSystem/src/asset/资产库.h"
//获取资产句柄表
#include "Engine/EngineRenderer/src/render/Asset/句柄表.h"
//获取事件终端
#include "Engine/EngineFoundation/src/event/Event_Terminal/事件终端.h"
//获取 JSON
#include <nlohmann/json.hpp>

/*
资产热重载桥（资产导入及管理系统 · 一期）
订阅 Asset/Changed、Asset/BatchChanged、Asset/Reload，把待重建标识入队；
由调用方在帧间调用 pump 执行：按资产库给出的依赖顺序、先等在途帧结束，再逐个重建并回报。
接口双轨原则：事件入口只做载荷解析与入队；重建能力由 `asset_rebuild` 等 public API 提供。
*/
namespace SilverEngine
{
	//资产热重载桥
	class Asset_Reload_Bridge
	{
	public:
		//事件终端
		Event_Terminal event_terminal;
	private:
		//渲染器
		Renderer* renderer = nullptr;
		//资产库（只读查询）
		Asset_Library* library = nullptr;
		//权限密钥
		uint64_t acl_key = 0;
		//是否已接入
		bool is_attached = false;
		//待重建队列（同帧去重）
		std::unordered_set<Asset_Id> queue;
		//句柄表
		Asset_Handle_Table handles;

		//事件接收入口
		void event_process(std::shared_ptr<Event> evt);
		//从事件载荷收集待重建标识
		void event_ids_collect(const std::shared_ptr<Event>& evt,
			std::vector<Asset_Id>& ids) const;
		//释放记录持有的旧资源
		void record_resources_release(Asset_Record& record);
		//重建单个资产（写回记录）
		bool rebuild_internal(const Asset_Id& id, Asset_Record& record_out,
			std::string& message_out);
		//发布重载结果
		void result_publish(const Asset_Id& id, bool success, const std::string& message,
			uint64_t generation);

	public:
		//构造函数
		Asset_Reload_Bridge(Renderer& renderer, Asset_Library& library);
		//析构函数（释放记录资源）
		~Asset_Reload_Bridge(void);
		//不可拷贝
		Asset_Reload_Bridge(const Asset_Reload_Bridge&) = delete;
		Asset_Reload_Bridge& operator=(const Asset_Reload_Bridge&) = delete;

		//事件终端接入（注册接收入口、接入中转站、登记订阅）
		bool attach(void);
		//停止处理事件（一期不发送退出协议，仅置内部开关）
		void detach(void);
		//是否已接入
		bool attached(void) const;

		// ———— 记录登记（载入方调用）————

		//登记记录（材质可传全部句柄）
		bool asset_record_register(const Asset_Id& id, Asset_Type type,
			const std::string& path, uint64_t handle,
			const std::vector<Material_Handle>& materials = {});
		//读取记录
		bool asset_record_get(const Asset_Id& id, Asset_Record& out) const;
		//取代次
		uint64_t asset_generation_get(const Asset_Id& id) const;
		//记录数量
		uint32_t asset_record_count(void) const;

		// ———— 重建（public API）————

		//重建单个资产（返回新句柄；动画为 0，请用重载取片段）
		bool asset_rebuild(const Asset_Id& id, uint64_t& new_handle);
		//重建单个动画片段
		bool asset_rebuild_clip(const Asset_Id& id, std::shared_ptr<Animation_Clip>& clip_out);
		//按依赖顺序批量重建（返回成功条数）
		uint32_t asset_rebuild_batch(const std::vector<Asset_Id>& ids);

		// ———— 帧间泵 ————

		//处理队列（返回处理条数；内部先等帧空闲，再按依赖顺序重建）
		uint32_t pump(void);
		//待处理数量
		uint32_t pending_count(void) const;
	};
}
