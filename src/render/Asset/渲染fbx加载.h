#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//渲染器门面（资源创建 / 卸载）
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
//动画片段与骨架（片段构建结果类型）
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"
#include "Engine/EngineRenderer/src/render/Animation/动画姿态.h"
//FBX 解析结果（Foundation 纯 CPU 数据）
#include "Engine/EngineFoundation/src/loader/assets/Fbx_Loader/fbx加载器.h"

/*
渲染层 FBX 加载（2026-12-16 新增）
职责：把 Foundation 解析出的 Fbx_Asset 转换为渲染资源（网格 / 材质 / 骨架 / 动画片段）：
  网格 —— 多图元合并为分段网格（静态）或蒙皮网格（带骨骼）；失败回退已建资源；
  材质 —— PBR 标量 ＋ 基础色 / 法线 / 粗糙度 / 金属度 / 遮蔽 / 自发光贴图（内嵌字节优先，外部相对路径回退）；
  骨架 —— 经系统层 `fbx_skeleton_asset_build` 转换；
  动画 —— Fbx_Animation → Animation_Clip（骨骼名 ＋ 通道 + 关键帧）。
本模块只做转换与资源创建，不解析文件格式、不做坐标轴翻转与单位缩放。
*/
namespace SilverEngine
{
	/*
	网格构建（由已解析的 Fbx_Asset 创建网格资源）
	含蒙皮图元时按蒙皮网格创建（多图元顶点 / 索引拼接，bone_count 取骨骼数）；
	否则按静态分段网格创建（图元 → 分段，material 为材质槽下标，缺材质按 0）。
	成功写出句柄与是否蒙皮 / 骨骼数（可空）；失败清空句柄。
	*/
	bool fbx_mesh_build(Renderer& renderer, const Fbx_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	//从 FBX 文件创建网格（内部解析一次；失败清空句柄）
	bool fbx_mesh_load(Renderer& renderer, const std::string& path, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	/*
	材质构建（由已解析的 Fbx_Asset 创建材质与贴图）
	base_dir 为外部贴图相对基准目录（FBX 所在目录，含末尾分隔符）；
	textures_out 返回本次创建的纹理句柄（调用方负责随材质一起卸载）；失败整体回退。
	*/
	bool fbx_material_build(Renderer& renderer, const Fbx_Asset& asset, const std::string& base_dir,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);

	//从 FBX 文件创建材质（内部解析一次）
	bool fbx_material_load(Renderer& renderer, const std::string& path,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);

	//骨架构建（Fbx_Asset → Skeleton_Asset；经系统层转换入口；骨骼数超过单演员上限拒绝）
	bool fbx_skeleton_build(const Fbx_Asset& asset, Skeleton_Asset& receiver);

	//从 FBX 文件构建骨架
	bool fbx_skeleton_load(const std::string& path, Skeleton_Asset& receiver);

	//动画片段构建（clip_index 为 Fbx_Asset::animations 下标；失败清空输出）
	bool fbx_animation_build(const Fbx_Asset& asset, uint32_t clip_index, Animation_Clip& receiver);

	//从 FBX 文件加载动画片段（共享指针输出；失败清空输出）
	bool fbx_animation_load(const std::string& path, uint32_t clip_index,
		std::shared_ptr<const Animation_Clip>& clip_out);

	//读取 FBX 动画名称清单（诊断 / 切换用；失败清空输出）
	bool fbx_animation_names(const Fbx_Asset& asset, std::vector<std::string>& names_out);
	bool fbx_animation_names_load(const std::string& path, std::vector<std::string>& names_out);
}
