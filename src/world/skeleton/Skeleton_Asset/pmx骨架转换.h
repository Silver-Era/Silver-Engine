#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取 PMX 解析结果（Foundation 纯数据类型）
#include "Engine/EngineFoundation/src/loader/assets/Pmx_Loader/pmx加载器.h"
//获取骨骼资产
#include "骨骼资产.h"

/*
PMX 骨架转换（2026-12-18 新增）
把 Pmx_Asset 的骨骼表转换为系统层 Skeleton_Asset：
  1) 按父链深度升序排序骨骼（父先于子），父下标随排序重映射；
  2) 绑定局部平移 = 本骨骼位置 − 父骨骼位置（根骨骼为绝对位置）；
  3) 绑定旋转为单位四元数、缩放为 1；逆绑定矩阵由绑定世界变换求逆（纯平移，取负位置）；
  4) 空骨架、空名、重名、父下标越界一律拒绝并清空输出（复用 Skeleton_Asset::build 校验）。
*/
namespace SilverEngine
{
    //从 PMX 骨骼表构建骨架资产
    bool pmx_skeleton_asset_build(const Pmx_Asset& pmx_asset, Skeleton_Asset& receiver);
}
