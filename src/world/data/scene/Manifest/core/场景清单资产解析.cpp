//获取清单资产解析声明
#include "../场景清单资产解析.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//按资产库解析清单 GUID 引用
	bool scene_manifest_asset_resolve(Scene_Manifest& manifest, const Asset_Library& library,
		uint32_t* unresolved_out)
	{
		//未解析数量
		uint32_t unresolved = 0;

		//网格引用
		for (auto& reference : manifest.meshes)
		{
			//非标识引用跳过
			if (!reference.by_asset)
				continue;
			//查询相对路径
			std::string path;
			if (!library.asset_path_get(reference.asset, path))
			{
				unresolved += 1;
				logger.warn("场景清单:: 网格资产标识未登记（{}）", asset_id_text(reference.asset));
				continue;
			}
			//改写为路径并清除标记
			reference.path = path;
			reference.by_asset = false;
		}

		//材质库引用
		for (auto& reference : manifest.materials)
		{
			//非标识引用跳过
			if (!reference.by_asset)
				continue;
			//查询相对路径
			std::string path;
			if (!library.asset_path_get(reference.asset, path))
			{
				unresolved += 1;
				logger.warn("场景清单:: 材质资产标识未登记（{}）", asset_id_text(reference.asset));
				continue;
			}
			//改写为路径并清除标记
			reference.path = path;
			reference.by_asset = false;
		}

		//写出未解析数量
		if (unresolved_out != nullptr)
			*unresolved_out = unresolved;
		return unresolved == 0;
	}
}
