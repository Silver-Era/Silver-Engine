#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//渲染器门面（资源创建 / 卸载）
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
//动画片段与骨架（片段构建结果类型）
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"
#include "Engine/EngineRenderer/src/render/Animation/动画姿态.h"
//PMX / VMD 解析结果（Foundation 纯 CPU 数据）
#include "Engine/EngineFoundation/src/loader/assets/Pmx_Loader/pmx加载器.h"
#include "Engine/EngineFoundation/src/loader/assets/Vmd_Loader/vmd加载器.h"

/*
渲染层 PMX / VMD 加载（2026-12-18 新增）
职责：把 Foundation 解析出的 Pmx_Asset / Vmd_Asset 转换为渲染资源：
  网格 —— 顶点转 Skinned_Vertex（四槽关节与归一化权重），材质分段直接复用，形态目标转 Morph_Set；
  材质 —— 反照率贴图与 diffuse 色调、toon ramp 贴图（模型内或共享 toon）、sphere map（乘算 / 加算）、
          逐物体卡通覆盖（不继承全局量化）、双面与透明混合；
  骨架 —— 经系统层 `pmx_skeleton_asset_build` 转换（父链深度排序 ＋ 绑定姿态推导）；
  动画 —— Vmd_Asset → Animation_Clip（骨骼平移 / 旋转轨道 ＋ 形态权重轨道，30 FPS 转秒）。
本模块只做转换与资源创建，不解析文件格式、不做坐标换算。
*/
namespace SilverEngine
{
	//网格构建（PMX 顶点与分段 → 蒙皮分段网格 ＋ 形态目标；失败清空句柄）
	bool pmx_mesh_build(Renderer& renderer, const Pmx_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	//从 PMX 文件创建网格（内部解析一次；失败清空句柄）
	bool pmx_mesh_load(Renderer& renderer, const std::string& path, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	/*
	材质构建（由已解析的 Pmx_Asset 创建材质与贴图）
	base_dir 为外部贴图相对基准目录（PMX 所在目录，含末尾分隔符）；
	textures_out 返回本次创建的纹理句柄（调用方负责随材质一起卸载）；失败整体回退。
	*/
	bool pmx_material_build(Renderer& renderer, const Pmx_Asset& asset, const std::string& base_dir,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);

	//从 PMX 文件创建材质（内部解析一次）
	bool pmx_material_load(Renderer& renderer, const std::string& path,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);

	//骨架构建（Pmx_Asset → Skeleton_Asset；经系统层转换入口；骨骼数超过单演员上限拒绝）
	bool pmx_skeleton_build(const Pmx_Asset& asset, Skeleton_Asset& receiver);

	//从 PMX 文件构建骨架
	bool pmx_skeleton_load(const std::string& path, Skeleton_Asset& receiver);

	//动画片段构建（Vmd_Asset → Animation_Clip；失败清空输出）
	bool vmd_animation_build(const Vmd_Asset& asset, Animation_Clip& receiver);

	//从 VMD 文件加载动画片段（共享指针输出；失败清空输出）
	bool vmd_animation_load(const std::string& path, std::shared_ptr<const Animation_Clip>& clip_out);
}
