#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"

//游戏引擎命名空间
namespace SilverEngine
{
	/*
	资产模块事件词汇
	资产库以事件协议对外提供扫描 / 查询 / 变更 / 重载入口；
	事件协议为可选接口，等价能力必须同时具备 public API（接口双轨原则）。
	*/
	namespace asset_event
	{
		//事件类别
		inline constexpr const char* category = "Asset";

		// ———— 配置（应用层适配；非自动发现）————

		//配置投递
		inline constexpr const char* config = "Config";
		//配置卸载
		inline constexpr const char* config_unload = "ConfigUnload";

		// ———— 资产库接收 ————

		//扫描请求
		inline constexpr const char* scan = "Scan";
		//查询请求
		inline constexpr const char* query = "Query";

		// ———— 资产库 / 缓存桥发出 ————

		//扫描结果
		inline constexpr const char* scan_result = "ScanResult";
		//查询结果
		inline constexpr const char* query_result = "QueryResult";
		//单个资产变更
		inline constexpr const char* changed = "Changed";
		//批量资产变更
		inline constexpr const char* batch_changed = "BatchChanged";
		//重载请求
		inline constexpr const char* reload = "Reload";
		//重载结果（逐条）
		inline constexpr const char* reload_result = "ReloadResult";
		//卸载请求
		inline constexpr const char* unload = "Unload";

		// ———— 载荷字段名 ————

		//单个资产标识（32 位小写十六进制）
		inline constexpr const char* field_id = "id";
		//资产标识数组
		inline constexpr const char* field_ids = "ids";
		//相对路径
		inline constexpr const char* field_path = "path";
		//相对路径数组
		inline constexpr const char* field_paths = "paths";
		//资产类型
		inline constexpr const char* field_type = "type";
		//变更原因
		inline constexpr const char* field_reason = "reason";
		//操作结果
		inline constexpr const char* field_success = "success";
		//结果说明
		inline constexpr const char* field_message = "message";
		//资源代次
		inline constexpr const char* field_generation = "generation";
		//数量
		inline constexpr const char* field_count = "count";
		//错误清单
		inline constexpr const char* field_errors = "errors";
		//依赖标识数组
		inline constexpr const char* field_dependencies = "dependencies";
		//资产根
		inline constexpr const char* field_root = "root";
		//全量标记
		inline constexpr const char* field_all = "all";
		//配置基准目录
		inline constexpr const char* field_base = "base";
		//配置回退层级
		inline constexpr const char* field_scope = "scope";

		// ———— 配置回退层级取值 ————

		//仅回退导入默认选项
		inline constexpr const char* scope_import = "import";
		//同时回退导入默认选项与配置登记的资产根
		inline constexpr const char* scope_all = "all";
	}
}
