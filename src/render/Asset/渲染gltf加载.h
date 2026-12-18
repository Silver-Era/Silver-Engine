#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//渲染器门面（资源创建 / 卸载）
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
//动画片段与骨架（glTF 动画 / 骨架转换）
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"
#include "Engine/EngineRenderer/src/render/Animation/动画姿态.h"
//glTF 解析结果（Foundation 纯 CPU 数据）
#include "Engine/EngineFoundation/src/loader/assets/Gltf_Loader/gltf加载器.h"

/*
渲染层 glTF 加载（2026-12-16 新增；2026-12-18 补全蒙皮 / 动画 / 形态目标）
职责：把 Foundation 解析出的 Gltf_Asset（.gltf / .glb）转换为渲染资源：
  网格 —— 静态：节点世界变换（parent 链累乘）烘焙到顶点；蒙皮：JOINTS_0 / WEIGHTS_0 转 Skinned_Vertex；
          多图元合并为分段网格；形态目标转 Morph_Set；缺法线由解析器补齐；
  材质 —— PBR 标量 ＋ 基础色 / 法线 / 金属度粗糙度（分通道拆成粗糙度与金属度两张）/ 遮蔽 / 自发光贴图；
          外部 uri 相对文件目录加载，内嵌 bufferView 字节走内存解码；
  骨架 —— 经系统层 `gltf_skeleton_asset_build` 转换；
  动画 —— Gltf_Animation → Animation_Clip（平移 / 旋转 / 缩放 / 形态权重轨道）。
*/
namespace SilverEngine
{
	//网格构建（节点世界变换烘焙 / 蒙皮 / 形态目标 ＋ 多图元分段合并；失败清空句柄）
	bool gltf_mesh_build(Renderer& renderer, const Gltf_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	//从 glTF / GLB 文件创建网格（内部解析一次）
	bool gltf_mesh_load(Renderer& renderer, const std::string& path, Mesh_Handle& mesh_out,
		bool* skinned_out = nullptr, uint32_t* bone_count_out = nullptr);

	//骨架构建（Gltf_Asset 指定蒙皮 → Skeleton_Asset；骨骼数超上限拒绝）
	bool gltf_skeleton_build(const Gltf_Asset& asset, int skin_index, Skeleton_Asset& receiver);
	//从 glTF / GLB 文件构建骨架
	bool gltf_skeleton_load(const std::string& path, int skin_index, Skeleton_Asset& receiver);

	//动画片段构建（Gltf_Asset::animations 下标；失败清空输出）
	bool gltf_animation_build(const Gltf_Asset& asset, uint32_t animation_index, Animation_Clip& receiver);
	//从 glTF / GLB 文件加载动画片段（共享指针输出）
	bool gltf_animation_load(const std::string& path, uint32_t animation_index,
		std::shared_ptr<const Animation_Clip>& clip_out);
	//读取动画名称清单
	bool gltf_animation_names(const Gltf_Asset& asset, std::vector<std::string>& names_out);
	bool gltf_animation_names_load(const std::string& path, std::vector<std::string>& names_out);

	/*
	材质构建（由已解析的 Gltf_Asset 创建材质与贴图）
	base_dir 为外部图像相对基准目录（glTF 所在目录，含末尾分隔符）；
	textures_out 返回本次创建的纹理句柄（调用方负责随材质一起卸载）；失败整体回退。
	*/
	bool gltf_material_build(Renderer& renderer, const Gltf_Asset& asset, const std::string& base_dir,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);

	//从 glTF / GLB 文件创建材质（内部解析一次）
	bool gltf_material_load(Renderer& renderer, const std::string& path,
		std::vector<Material_Handle>& materials_out, std::vector<std::string>* names_out = nullptr,
		std::vector<uint64_t>* textures_out = nullptr);
}
