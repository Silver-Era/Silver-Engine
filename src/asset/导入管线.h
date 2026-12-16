#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取资产库（类型、标识与默认选项）
#include "资产库.h"
//获取 JSON
#include <nlohmann/json.hpp>

/*
导入管线（资产导入及管理系统 · 一期）
职责：给定源文件路径，按类型校验内容、生成或沿用标识、写出 meta、回报统计。
边界：只调用 Foundation 解析器与系统层资产数据类型，不建 GPU 资源；不自行发现资产根。
*/
namespace SilverEngine
{
	//导入选项
	struct Import_Options
	{
		//是否写出 meta
		bool write_meta = true;
		//是否沿用已有 meta 的标识
		bool keep_existing_meta = true;
		//纹理单边尺寸上限（0 表示不限制）
		uint32_t texture_max_size = 16384;
		//资产根（相对路径基准；空表示只取文件名）
		std::string root;
	};

	//单次导入报告
	struct Import_Report
	{
		//是否成功
		bool ok = false;
		//资产标识
		Asset_Id id{};
		//资产类型
		Asset_Type type = Asset_Type::Mesh;
		//相对路径
		std::string source;
		//内容哈希
		uint64_t content_hash = 0;
		//内容哈希是否有效
		bool content_hash_valid = false;
		//失败说明
		std::string message;
		//警告清单（非 2 的幂、超大尺寸等）
		std::vector<std::string> warnings;
		//导入设置（写入 meta 的 import 段）
		nlohmann::json import = nlohmann::json::object();
		//依赖标识
		std::vector<Asset_Id> dependencies;
		//条目统计（网格顶点数 / 材质条数 / 纹理宽度 / 摆放数等）
		uint32_t item_count = 0;
	};

	//批量导入报告
	struct Import_Batch_Report
	{
		//成功数量
		uint32_t imported = 0;
		//失败数量
		uint32_t failed = 0;
		//逐条报告
		std::vector<Import_Report> reports;
	};

	//按扩展名推断资产类型（无法唯一推断返回假）
	bool asset_type_detect(const std::string& path, Asset_Type& out);

	//导入单个文件（自动推断类型）
	bool asset_import_file(const std::string& path, const Import_Options& options,
		Import_Report& out);

	//按指定类型导入单个文件
	bool asset_import_file_as(const std::string& path, Asset_Type type,
		const Import_Options& options, Import_Report& out);

	//批量导入目录（递归；跳过 .meta 文件）
	bool asset_import_tree(const std::string& root, const Import_Options& options,
		Import_Batch_Report& out);

	//从资产库默认选项构造导入选项
	Import_Options import_options_from_library(const Asset_Library& library,
		const std::string& root);
}
