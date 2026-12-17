#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取 FBX 解析结果（Foundation 纯数据类型）
#include "Engine/EngineFoundation/src/loader/assets/Fbx_Loader/fbx加载器.h"
//获取骨骼资产
#include "骨骼资产.h"

/*
FBX 骨架转换（2026-12-16 新增）
把 Foundation 解析出的 Fbx_Bone 列表转换为系统层 Skeleton_Asset：
  1) 逐骨骼复制名称、父下标、绑定局部变换与列主序逆绑定矩阵；
  2) 碰撞子部件模板保持默认未绑定（part_ID = 0xFFFF）；
  3) 空骨架、空名、重名、父下标越界一律拒绝并清空输出（复用 Skeleton_Asset::build 校验）。
*/
namespace SilverEngine
{
    //从 FBX 骨架段构建骨架资产
    bool fbx_skeleton_asset_build(const Fbx_Asset& fbx_asset, Skeleton_Asset& receiver);
}
