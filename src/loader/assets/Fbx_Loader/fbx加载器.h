#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//网格数据类型（Vertex / Mesh_Data / Skinned_Vertex）
#include "Engine/EngineFoundation/src/loader/assets/Mesh_Loader/网格加载器.h"

/*
FBX 解析器（2026-12-16 新增）
本头 Vulkan-free：只把 .fbx（Binary 7.4 / ASCII）解析为引擎自有的纯 CPU 数据；
不创建 GPU 资源、不解码贴图、不做坐标轴翻转与单位缩放（保留 FBX 原始数值）。

解析结果按「网格 / 材质 / 纹理 / 骨架 / 动画」分组：
  网格 —— 每个节点网格按材质拆分为图元，图元复用 `Mesh_Data`，带蒙皮时附 `Skinned_Vertex`；
  材质 —— PBR 标量字段与各贴图引用下标（-1 表示无）；
  纹理 —— 外部相对路径或内嵌图像字节；
  骨架 —— 父下标小于自身下标的骨骼表（含局部绑定变换与列主序逆绑定矩阵）；
  动画 —— 按骨骼名与通道组织的关键帧（时间已转为秒，旋转为 xyzw 四元数）。
静态模型与绑定模型共用同一入口；骨架存在即填充 `bones` 与图元蒙皮字段。
任何失败（路径不可读 / 非 FBX / 空内容 / 骨骼越界 / 动画时长非法）一律返回假并清空输出，不做部分构建。
*/
namespace SilverEngine
{
    //FBX 动画通道
    enum class Fbx_Channel : uint8_t
    {
        //平移（value 的 xyz 有效）
        Translation = 0,
        //旋转（value 为四元数 xyzw）
        Rotation = 1,
        //缩放（value 的 xyz 有效）
        Scale = 2,
        //形态目标权重（bone 字段为目标名，value 的 x 为权重；2026-12-18 新增）
        Morph = 3,
    };

    /*
    FBX 图元（单材质子网格）
    material 为 Fbx_Asset::materials 下标（-1 表示无材质）；
    skinned_vertices 非空表示蒙皮图元，与 data.vertices 等长，bone_count 为骨架骨骼数。
    */
    struct Fbx_Primitive
    {
        //顶点与索引
        Mesh_Data data;
        //材质下标（-1 表示无材质）
        int material = -1;
        //蒙皮顶点（与 data.vertices 等长；空表示非蒙皮）
        std::vector<Skinned_Vertex> skinned_vertices;
        //蒙皮骨骼数（0 表示非蒙皮）
        uint32_t bone_count = 0;
    };

    //FBX 网格（节点网格；可含多个材质图元）
    struct Fbx_Mesh
    {
        //网格名（节点名优先）
        std::string name;
        //图元集合（至少一个）
        std::vector<Fbx_Primitive> primitives;
        //形态目标集合（2026-12-18 新增；空表示无形态键）
        std::vector<Morph_Target> morph_targets;
    };

    /*
    FBX 纹理
    外部文件只记录 relative_path；内嵌图像只记录 embedded_bytes 与 mime_type。
    图像字节不解码，由调用方按需交给图像加载器或渲染层。
    */
    struct Fbx_Texture
    {
        //纹理名
        std::string name;
        //外部相对路径（空串表示内嵌或无路径；分隔符统一为正斜杠）
        std::string relative_path;
        //内嵌图像字节（空表示外部文件）
        std::vector<uint8_t> embedded_bytes;
        //内嵌图像 MIME（可空）
        std::string mime_type;
    };

    /*
    FBX 材质
    贴图字段为 Fbx_Asset::textures 下标（-1 表示无）；
    alpha_mode：0 不透明 / 1 遮罩 / 2 混合。
    */
    struct Fbx_Material
    {
        //材质名
        std::string name;
        //基础颜色（RGBA）
        float base_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        //金属度
        float metallic = 0.0f;
        //粗糙度
        float roughness = 1.0f;
        //自发光颜色（RGB）
        float emissive[3] = { 0.0f, 0.0f, 0.0f };
        //透明模式（0 不透明 / 1 遮罩 / 2 混合）
        int alpha_mode = 0;
        //是否双面
        bool double_sided = false;
        //基础颜色贴图下标（-1 表示无）
        int base_color_texture = -1;
        //法线贴图下标（-1 表示无）
        int normal_texture = -1;
        //金属度贴图下标（-1 表示无）
        int metallic_texture = -1;
        //粗糙度贴图下标（-1 表示无）
        int roughness_texture = -1;
        //环境光遮蔽贴图下标（-1 表示无）
        int occlusion_texture = -1;
        //自发光贴图下标（-1 表示无）
        int emissive_texture = -1;
    };

    /*
    FBX 骨骼
    局部变换按「先缩放、再旋转、最后平移」作用于父骨骼空间；
    inverse_bind 为列主序逆绑定矩阵（取自蒙皮簇的几何到骨骼矩阵；无簇时为单位阵）。
    */
    struct Fbx_Bone
    {
        //骨骼名
        std::string name;
        //父骨骼下标（-1 表示根）
        int32_t parent = -1;
        //绑定局部平移
        float bind_translation[3] = { 0.0f, 0.0f, 0.0f };
        //绑定局部旋转（x、y、z、w）
        float bind_rotation[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        //绑定局部缩放
        float bind_scale[3] = { 1.0f, 1.0f, 1.0f };
        //逆绑定矩阵（列主序）
        float inverse_bind[16] = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f };
    };

    //FBX 动画关键帧
    struct Fbx_Animation_Key
    {
        //时间（秒；非负且严格递增）
        float time = 0.0f;
        //值（平移 / 缩放用 xyz，旋转用 xyzw）
        float value[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    //FBX 动画轨道
    struct Fbx_Animation_Track
    {
        //目标骨骼名
        std::string bone;
        //目标通道
        Fbx_Channel channel = Fbx_Channel::Translation;
        //关键帧（时间严格递增）
        std::vector<Fbx_Animation_Key> keys;
    };

    //FBX 动画
    struct Fbx_Animation
    {
        //动画名（取自动画栈名）
        std::string name;
        //时长（秒）
        float duration = 0.0f;
        //轨道集合（至少一条）
        std::vector<Fbx_Animation_Track> tracks;
    };

    //FBX 资产（解析结果）
    struct Fbx_Asset
    {
        //网格集合
        std::vector<Fbx_Mesh> meshes;
        //材质集合
        std::vector<Fbx_Material> materials;
        //纹理集合
        std::vector<Fbx_Texture> textures;
        //骨骼集合（空表示无骨架）
        std::vector<Fbx_Bone> bones;
        //动画集合
        std::vector<Fbx_Animation> animations;
    };

    //FBX 加载选项
    struct Fbx_Load_Options
    {
        //单文件体量上限（字节；默认 256 MiB）
        uintmax_t file_size_limit = 256ull * 1024ull * 1024ull;
        //是否解析骨架
        bool load_skeleton = true;
        //是否解析动画
        bool load_animation = true;
        /*
        是否把世界单位自动归一化为米（默认开启，2026-12-17 新增）
        按 FBX GlobalSettings 的 UnitScaleFactor（ufbx settings.unit_meters）缩放：
        厘米口径（unit_meters = 0.01）整体 ×0.01，米口径（1.0）保持不变。
        缩放范围：静态图元顶点位置、骨骼绑定平移、逆绑定矩阵线性与平移、动画平移关键帧；
        旋转、缩放、法线与蒙皮网格局部顶点不变（蒙皮公式下等价于世界整体缩放）。
        */
        bool normalize_units = true;
        /*
        是否把坐标轴自动归一化为引擎口径（右手 Y-up；默认关闭，2026-12-18 新增）
        依据 ufbx 场景 settings.axes 判定；当文件非右手 Y-up 时对静态顶点位置 / 法线、
        骨骼绑定平移与旋转、逆绑定矩阵、动画平移 / 旋转关键帧施加统一换算旋转。
        */
        bool normalize_axes = false;
        /*
        动画烘焙采样率（FPS；默认 30 保持现状，可设 60 / 24 等；2026-12-18 新增）
        用于 ufbx_bake_anim 的 resample_rate 与形态权重采样密度；非法值（非有限或不在 (0, 240]）回落 30。
        */
        float animation_fps = 30.0f;
    };

    /*
    FBX 加载器
    load_file —— 解析 .fbx 为 Fbx_Asset；失败返回假并清空输出。
    */
    class Fbx_Loader
    {
    public:
        //加载 FBX 文件
        static bool load_file(const std::string& path, Fbx_Asset& receiver,
            const Fbx_Load_Options& options = Fbx_Load_Options{});
    };
}
