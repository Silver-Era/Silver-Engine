//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取模块内部辅助设施
#include "资产库内部.h"
//获取资产元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取路径存在性检查
#include "Engine/EngineFoundation/src/detail/methods/文件路径可用性校验.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//文件内部辅助设施（不对外暴露）
	namespace
	{
		//遍历资产根（源文件与 meta 文件分类收集）
		bool root_walk(const path& root, vector<path>& sources, vector<path>& metas)
		{
			//错误码
			error_code code;
			//递归迭代器（跳过无权限目录）
			std::filesystem::recursive_directory_iterator iterator(root,
				std::filesystem::directory_options::skip_permission_denied, code);
			const std::filesystem::recursive_directory_iterator end;
			//迭代器创建失败
			if (code)
				return false;
			for (; iterator != end; iterator.increment(code))
			{
				//单步异常跳过
				if (code)
				{
					code.clear();
					continue;
				}
				//只收普通文件
				if (!iterator->is_regular_file(code))
				{
					code.clear();
					continue;
				}
				//按扩展名分类
				const path& file = iterator->path();
				if (file.extension() == ".meta")
					metas.push_back(file);
				else
					sources.push_back(file);
			}
			return true;
		}
	}

	//扫描指定资产根
	bool Asset_Library::scan(const std::string& absolute_root, Asset_Scan_Report& report)
	{
		//清零报告
		report = Asset_Scan_Report{};
		//根规范化
		const path root = detail::path_normalize(detail::string_to_path(absolute_root));
		//根非法
		error_code code;
		if (root.empty() || !std::filesystem::exists(root, code) ||
			!std::filesystem::is_directory(root, code))
			return false;

		//收集源文件与 meta 文件
		vector<path> sources;
		vector<path> metas;
		if (!root_walk(root, sources, metas))
			return false;

		//逐一配对 meta 并登记
		for (const auto& source : sources)
		{
			//相对路径（正斜杠）
			const string relative = detail::asset_relative_text(root, source);
			if (relative.empty())
				continue;
			//meta 路径（源路径 ＋ ".meta"）
			const string meta_text = detail::path_to_string(source) + ".meta";
			if (!detail::path_exists(meta_text))
			{
				report.errors.push_back({ relative, "缺少 meta" });
				continue;
			}
			//读取 meta
			Asset_Meta meta;
			if (!asset_meta_read(meta_text, meta))
			{
				report.errors.push_back({ relative, "meta 非法" });
				continue;
			}
			//source 字段必须与文件位置一致
			if (detail::asset_path_key(meta.source) != detail::asset_path_key(relative))
			{
				report.errors.push_back({ relative, "meta 的 source 与文件位置不一致" });
				continue;
			}
			//标识重复
			if (assets.find(meta.id) != assets.end())
			{
				report.errors.push_back({ relative, "GUID 重复" });
				continue;
			}
			//登记索引与代次
			path_index[detail::asset_path_key(relative)] = meta.id;
			generations.emplace(meta.id, 0);
			assets.emplace(meta.id, meta);
			report.assets += 1;
		}

		//依赖校验与反向依赖重建（覆盖全部资产，与扫描单个根无关）
		dependents.clear();
		for (const auto& entry : assets)
		{
			for (const auto& dependency : entry.second.dependencies)
			{
				//依赖未登记
				if (assets.find(dependency) == assets.end())
				{
					string relative;
					asset_path_get(entry.first, relative);
					report.errors.push_back({ relative, "悬空依赖 " + asset_id_text(dependency) });
					continue;
				}
				//登记反向依赖
				dependents[dependency].push_back(entry.first);
			}
		}

		//孤儿 meta（有 meta 无源文件）
		for (const auto& meta_file : metas)
		{
			//去掉尾部 ".meta" 得到源路径
			string source_text = detail::path_to_string(meta_file);
			source_text.erase(source_text.size() - 5);
			if (!detail::path_exists(source_text))
				report.errors.push_back({ detail::asset_relative_text(root, meta_file), "孤儿 meta" });
		}
		return true;
	}

	//扫描全部已登记资产根
	bool Asset_Library::scan_all(Asset_Scan_Report& report)
	{
		//清零报告
		report = Asset_Scan_Report{};
		//逐根累计
		for (const auto& root : roots)
		{
			Asset_Scan_Report partial;
			if (!scan(root, partial))
				continue;
			report.assets += partial.assets;
			report.errors.insert(report.errors.end(), partial.errors.begin(), partial.errors.end());
		}
		return true;
	}
}
