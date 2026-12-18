#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取导入管线声明
#include "../导入管线.h"
//获取资产元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//相对路径（root 为空时只取文件名；统一正斜杠）
		std::string import_source_relative(const std::string& path_text, const std::string& root);

		//整文件 JSON 读取（失败返回假）
		bool import_json_read(const std::string& path_text, nlohmann::json& out);

		//按路径收集依赖（所指资产已有 meta 时登记标识）
		void import_dependency_collect(const std::string& absolute_path,
			std::vector<Asset_Id>& dependencies);

		//按 "@GUID" 文本收集依赖
		void import_dependency_collect_guid(const std::string& token,
			std::vector<Asset_Id>& dependencies);

		//校验通过后的收尾（哈希、标识、meta、报告）
		bool import_finish(const std::string& path_text, Asset_Type type,
			const Import_Options& options, Import_Report& out);

		//各类型导入器（返回假时 out.message 已写入原因）
		bool import_mesh(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_material(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_texture(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_animation(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_skeleton(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_level(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		bool import_manifest(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		//FBX 导入器（深度校验 ＋ 统计，2026-12-16 新增）
		bool import_fbx(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		//PMX 导入器（深度校验 ＋ 统计 ＋ 外部贴图依赖，2026-12-18 新增）
		bool import_pmx(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
		//VMD 导入器（深度校验 ＋ 统计，2026-12-18 新增）
		bool import_vmd(const std::string& path_text, const Import_Options& options,
			Import_Report& out);
	}
}
