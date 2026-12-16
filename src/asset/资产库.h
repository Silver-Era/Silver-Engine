#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取资产标识与元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取事件终端
#include "Engine/EngineFoundation/src/event/Event_Terminal/事件终端.h"
//获取 JSON
#include <nlohmann/json.hpp>

/*
资产库（资产导入及管理系统 · 一期）
职责：扫描资产根、配对 meta、建立「标识 ↔ 相对路径」双索引、维护依赖图与代次、
输出校验报告、发布变更事件、接收配置。
边界：只处理纯数据，不创建任何 GPU 资源；不解析资产内容（解析归 Foundation / 导入管线）。
线程口径：与引擎其余模块一致，由调用方在单线程（主线程或安全点）使用。
*/
namespace SilverEngine
{
	//资产校验错误
	struct Asset_Error
	{
		//出错文件（相对资产根的 UTF-8 路径）
		std::string path;
		//错误说明
		std::string message;
	};

	//扫描报告
	struct Asset_Scan_Report
	{
		//本次成功登记数量
		uint32_t assets = 0;
		//错误清单（缺 meta / meta 非法 / GUID 重复 / 悬空依赖 / 孤儿 meta）
		std::vector<Asset_Error> errors;
	};

	//导入默认选项（由配置覆盖）
	struct Asset_Import_Defaults
	{
		//是否写出 meta
		bool write_meta = true;
		//是否沿用已有 meta（标识稳定）
		bool keep_existing_meta = true;
		//纹理单边尺寸上限（0 表示不限制）
		uint32_t texture_max_size = 16384;
	};

	//配置回退层级（资产导入及管理系统 · 一期）
	enum class Asset_Config_Reset_Scope : uint8_t
	{
		//仅回退导入默认选项
		Import_Only = 0,
		//同时回退导入默认选项与配置登记的资产根
		Import_And_Roots = 1,
	};

	/*
	资产库
	公开接口为一等入口；事件协议（Asset/Scan、Asset/Query、Asset/Config 等）只做载荷解析与转调。
	*/
	class Asset_Library
	{
	public:
		//事件终端
		Event_Terminal event_terminal;
	private:
		//权限密钥
		uint64_t acl_key = 0;
		//资产表（标识 → 元数据）
		std::unordered_map<Asset_Id, Asset_Meta> assets;
		//路径索引（归一化相对路径 → 标识）
		std::unordered_map<std::string, Asset_Id> path_index;
		//反向依赖（被依赖标识 → 依赖方集合）
		std::unordered_map<Asset_Id, std::vector<Asset_Id>> dependents;
		//资源代次（标识 → 代次；重建成功时递增）
		std::unordered_map<Asset_Id, uint64_t> generations;
		//失效标记集合
		std::unordered_set<Asset_Id> stale;
		//已登记资产根（规范化绝对路径）
		std::vector<std::string> roots;
		//导入默认选项
		Asset_Import_Defaults import_defaults;
		//上次有效配置（卸载回退用）
		nlohmann::json config_snapshot = nlohmann::json();
		//配置登记的资产根（规范化绝对路径；用于分级回退）
		std::vector<std::string> config_roots;

		//事件接收入口
		void event_process(std::shared_ptr<Event> request);
		//定向应答（接收者为请求发起者）
		void event_reply(const std::shared_ptr<Event>& request, const char* tag,
			const nlohmann::json& payload);

	public:
		//构造函数
		Asset_Library();
		//析构函数
		~Asset_Library() = default;
		//事件终端接入（注册接收入口、接入中转站、登记订阅；成功返回真）
		bool attach(void);

		// ———— 资产根 ————

		//登记资产根（绝对路径；重复登记返回假）
		bool asset_root_add(const std::string& absolute_root);
		//移除资产根（同时移除该根下的登记项）
		bool asset_root_remove(const std::string& absolute_root);
		//清空全部资产根与登记项
		void asset_root_clear(void);
		//已登记资产根清单（规范化绝对路径）
		std::vector<std::string> asset_root_list(void) const;

		// ———— 扫描 ————

		//扫描指定资产根并登记（返回报告）
		bool scan(const std::string& absolute_root, Asset_Scan_Report& report);
		//扫描全部已登记资产根
		bool scan_all(Asset_Scan_Report& report);

		// ———— 索引查询 ————

		//按标识取相对路径
		bool asset_path_get(const Asset_Id& id, std::string& out) const;
		//按相对路径取标识
		bool asset_id_get(const std::string& relative_path, Asset_Id& out) const;
		//按标识取元数据
		bool asset_meta_get(const Asset_Id& id, Asset_Meta& out) const;
		//按标识取类型
		bool asset_type_get(const Asset_Id& id, Asset_Type& out) const;
		//按标识取代次（未登记返回 0）
		uint64_t asset_generation_get(const Asset_Id& id) const;
		//已登记资产数量
		uint32_t asset_count(void) const;

		// ———— 依赖图 ————

		//登记依赖（依赖不存在返回假）
		bool asset_dependency_add(const Asset_Id& id, const Asset_Id& dependency);
		//取直接依赖
		std::vector<Asset_Id> asset_dependency_list(const Asset_Id& id) const;
		//取直接依赖方
		std::vector<Asset_Id> asset_dependent_list(const Asset_Id& id) const;
		/*
		计算重载顺序
		先取「反向依赖闭包」，再按依赖先后做拓扑排序（被依赖者在前）；
		环上的回边被忽略，保证函数必定返回。
		*/
		std::vector<Asset_Id> asset_reload_order_build(const std::vector<Asset_Id>& ids) const;

		// ———— 失效标记 ————

		//标记失效
		void asset_stale_mark(const Asset_Id& id);
		//取出并清除失效标记
		bool asset_stale_take(const Asset_Id& id);

		// ———— 变更发布 ————

		//发布变更事件（单个走 Changed，多个走 BatchChanged）
		bool asset_changed_publish(const std::vector<Asset_Id>& ids, const std::string& reason);

		// ———— 配置（应用层适配）————

		//应用配置（roots / import / reload；base_dir 用于解析相对根）
		bool asset_config_apply(const nlohmann::json& config, const std::string& base_dir = {});
		/*
		回退配置（分级）
		Import_Only        仅回退导入默认选项与配置留档，保留已登记资产根；
		Import_And_Roots   同时移除由配置登记过的资产根（连带其下登记项），
		                   调用方显式添加的根不受影响。
		*/
		void asset_config_reset(Asset_Config_Reset_Scope scope = Asset_Config_Reset_Scope::Import_Only);
		//取导入默认选项
		Asset_Import_Defaults import_defaults_get(void) const;
	};
}
