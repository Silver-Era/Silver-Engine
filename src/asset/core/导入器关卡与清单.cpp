//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取导入器内部声明
#include "导入器内部.h"
//获取关卡文本
#include "Engine/EngineSystem/src/world/data/scene/Level/关卡文本.h"
//获取场景清单
#include "Engine/EngineSystem/src/world/data/scene/Manifest/场景清单.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取路径规范化
#include "Engine/EngineFoundation/src/detail/methods/文件路径规范化.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//关卡导入
		bool import_level(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//解析关卡文本
			Level_Data level;
			if (!level_text_read(path_text, level))
			{
				out.message = "关卡文本解析失败";
				return false;
			}
			//统计资产行数
			out.item_count = static_cast<uint32_t>(level.asset_lines.size());
			out.import = nlohmann::json::object({
				{"format", "level"},
				{"asset_lines", static_cast<uint32_t>(level.asset_lines.size())},
				{"materials", static_cast<uint32_t>(level.materials.size())}
				});

			//从资产行收集 "@GUID" 依赖
			for (const auto& line : level.asset_lines)
			{
				std::istringstream stream(line);
				std::string token;
				while (stream >> token)
					import_dependency_collect_guid(token, out.dependencies);
			}
			return true;
		}

		//场景清单导入
		bool import_manifest(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//解析清单
			Scene_Manifest manifest;
			if (!scene_manifest_parse(path_text, manifest))
			{
				out.message = "场景清单解析失败";
				return false;
			}
			//统计摆放数
			out.item_count = static_cast<uint32_t>(manifest.places.size());
			out.import = nlohmann::json::object({
				{"format", "manifest"},
				{"meshes", static_cast<uint32_t>(manifest.meshes.size())},
				{"materials", static_cast<uint32_t>(manifest.materials.size())},
				{"places", static_cast<uint32_t>(manifest.places.size())}
				});

			//清单所在目录（路径引用以它为基准）
			const std::filesystem::path base = string_to_path(path_text).parent_path();

			//网格引用依赖
			for (const auto& reference : manifest.meshes)
			{
				//空路径跳过
				if (reference.path.empty())
					continue;
				//GUID 引用
				if (reference.path.front() == '@')
					import_dependency_collect_guid(reference.path, out.dependencies);
				//路径引用（已有 meta 才登记）
				else
					import_dependency_collect(path_to_string(
						path_normalize(base / string_to_path(reference.path))), out.dependencies);
			}

			//材质库引用依赖
			for (const auto& reference : manifest.materials)
			{
				if (reference.path.empty())
					continue;
				if (reference.path.front() == '@')
					import_dependency_collect_guid(reference.path, out.dependencies);
				else
					import_dependency_collect(path_to_string(
						path_normalize(base / string_to_path(reference.path))), out.dependencies);
			}
			return true;
		}
	}
}
