#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取 glTF 解析结果（Foundation 纯数据类型）
#include "Engine/EngineFoundation/src/loader/assets/Gltf_Loader/gltf加载器.h"
//获取骨骼资产
#include "骨骼资产.h"

/*
glTF 骨架转换（2026-12-18 新增）
把 Gltf_Asset 的指定蒙皮转换为 Skeleton_Asset：
  1) 按节点层级深度升序排序关节（父先于子），父关节为最近祖先关节；
  2) 绑定局部变换取节点 TRS，逆绑定矩阵取 skin.inverse_bind_matrices（列主序；缺失保持单位阵）；
  3) 关节越界、空关节、重名 / 空名由 Skeleton_Asset::build 校验拒绝并清空输出。
*/
namespace SilverEngine
{
    //从 glTF 蒙皮构建骨架资产
    bool gltf_skeleton_asset_build(const Gltf_Asset& gltf_asset, int skin_index, Skeleton_Asset& receiver);
}
