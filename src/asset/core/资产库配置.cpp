//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取路径规范化
#include "Engine/EngineFoundation/src/detail/methods/文件路径规范化.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//应用配置
	bool Asset_Library::asset_config_apply(const nlohmann::json& config, const std::string& base_dir)
	{
		//配置必须是对象
		if (!config.is_object())
			return false;

		//资产根（相对 base_dir 解析）
		if (config.contains("roots"))
		{
			//格式检查
			if (!config["roots"].is_array())
				return false;
			for (const auto& item : config["roots"])
			{
				//根必须为非空字符串
				if (!item.is_string() || item.get<std::string>().empty())
					return false;
				//相对根与基准目录拼接
				std::filesystem::path root_path = detail::string_to_path(item.get<std::string>());
				if (!base_dir.empty() && root_path.is_relative())
					root_path = detail::string_to_path(base_dir) / root_path;
				//登记根
				asset_root_add(detail::path_to_string(detail::path_normalize(root_path)));
			}
		}

		//导入默认选项
		if (config.contains("import"))
		{
			//格式检查
			const auto& import = config["import"];
			if (!import.is_object())
				return false;
			//逐项覆盖
			if (import.contains("write_meta"))
			{
				if (!import["write_meta"].is_boolean())
					return false;
				import_defaults.write_meta = import["write_meta"].get<bool>();
			}
			if (import.contains("keep_existing_meta"))
			{
				if (!import["keep_existing_meta"].is_boolean())
					return false;
				import_defaults.keep_existing_meta = import["keep_existing_meta"].get<bool>();
			}
			if (import.contains("texture_max_size"))
			{
				if (!import["texture_max_size"].is_number_unsigned())
					return false;
				import_defaults.texture_max_size = import["texture_max_size"].get<uint32_t>();
			}
		}

		//重载策略等其余字段原样留档（缓存桥按需查询）
		config_snapshot = config;
		return true;
	}

	//回退默认配置
	void Asset_Library::asset_config_reset(void)
	{
		//导入选项回退默认
		import_defaults = Asset_Import_Defaults{};
		//配置留档清空（资产根为增量登记，不回退）
		config_snapshot = nlohmann::json();
	}

	//取导入默认选项
	Asset_Import_Defaults Asset_Library::import_defaults_get(void) const
	{
		return import_defaults;
	}
}
