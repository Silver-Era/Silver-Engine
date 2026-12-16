#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取场景清单
#include "场景清单.h"
//获取资产库
#include "Engine/EngineSystem/src/asset/资产库.h"

/*
场景清单资产解析（资产导入及管理系统 · 一期）
把清单中的 GUID 引用（`@<标识>`）按资产库改写为相对路径；
未登记标识计入未解析数量。返回是否全部解析成功。
*/
namespace SilverEngine
{
	//按资产库解析清单 GUID 引用
	bool scene_manifest_asset_resolve(Scene_Manifest& manifest, const Asset_Library& library,
		uint32_t* unresolved_out = nullptr);
}
