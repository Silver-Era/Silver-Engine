#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//网格数据类型（Morph_Target / Morph_Delta）
#include "Engine/EngineFoundation/src/loader/assets/Mesh_Loader/网格加载器.h"

/*
PMX 解析器（2026-12-18 新增）
本头 Vulkan-free：把 .pmx（2.0 / 2.1）解析为引擎自有的纯 CPU 数据；
不创建 GPU 资源、不解码贴图、不做刚体 / 物理模拟。

与 Fbx_Loader、Gltf_Loader 平级：
  PMX 为 MMD 模型格式（左手 Y-up）；解析阶段统一转换为引擎右手 Y-up（翻转 Z、反转面绕序），
  并可选把 MMD 常规单位（约 20 单位身高）归一化到米（默认 ×0.08，可在真实验收时标定）。
输出分组：
  网格 —— 顶点（位置 / 法线 / UV0 / 四槽蒙皮权重）与按材质顺序拼接的索引，材质分段记录索引范围；
  材质 —— diffuse / specular / ambient / 绘制标志 / 边 / 贴图与 sphere / toon 索引与模式；
  纹理 —— 相对路径（分隔符统一为正斜杠）；
  骨骼 —— 位置（已换算） / 父下标 / 标志 / IK 数据（一期仅保留不求值）；
  形态 —— 仅顶点 morph 转为 Morph_Target，其余类型解析后跳过并告警。
任何失败（路径不可读 / 非 PMX / 版本不支持 / 越界索引 / 空网格）一律返回假并清空输出。
*/
namespace SilverEngine
{
    //PMX 顶点权重类型
    enum class Pmx_Weight_Type : uint8_t
    {
        //单骨骼权重
        Bdef1 = 0,
        //双骨骼线性权重
        Bdef2 = 1,
        //四骨骼线性权重
        Bdef4 = 2,
        //双骨骼球面混合（一期按 BDEF2 近似）
        Sdef = 3,
        //四骨骼双四元数（一期按 BDEF4 近似）
        Qdef = 4,
    };

    /*
    PMX 顶点
    position / normal 已做左手 → 右手（Z 取反）与可选单位缩放；uv 为 UV0（附加 UV 解析时跳过）。
    joint / weight 为四槽蒙皮（未归一化的原始权重已归一化到和为 1；BDEF1 仅首槽有效）。
    */
    struct Pmx_Vertex
    {
        //位置（三维）
        float position[3] = { 0.0f, 0.0f, 0.0f };
        //法线（三维）
        float normal[3] = { 0.0f, 0.0f, 0.0f };
        //纹理坐标（二维）
        float uv[2] = { 0.0f, 0.0f };
        //关节下标（四槽）
        uint16_t joint[4] = { 0, 0, 0, 0 };
        //关节权重（四槽；和约等于 1）
        float weight[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        //原始权重类型（诊断用）
        Pmx_Weight_Type weight_type = Pmx_Weight_Type::Bdef1;
    };

    /*
    PMX 材质
    texture / sphere_texture 为 textures 下标（-1 表示无）；
    toon_shared 为真时 toon_index 为共享 toon 序号（0..9，对应 toon01..toon10），
    否则 toon_index 为 textures 下标（-1 表示无）。
    flags 为 PMX 原始绘制标志（bit0 双面 / bit1 地面阴影 / bit2 自阴影贴图 / bit3 受自阴影 /
    bit4 描边 / bit5 顶点色 / bit6 点绘制 / bit7 线绘制）。
    face_vertex_count 为该材质对应的索引数量（3 的倍数）。
    */
    struct Pmx_Material
    {
        //材质名
        std::string name;
        //材质英文名
        std::string name_english;
        //漫反射颜色（RGBA）
        float diffuse[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        //高光颜色（RGB）
        float specular[3] = { 0.0f, 0.0f, 0.0f };
        //高光强度
        float specular_sharpness = 0.0f;
        //环境光颜色（RGB）
        float ambient[3] = { 0.0f, 0.0f, 0.0f };
        //绘制标志
        uint8_t flags = 0;
        //描边颜色（RGBA）
        float edge_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        //描边宽度
        float edge_size = 0.0f;
        //漫反射贴图下标（-1 表示无）
        int32_t texture_index = -1;
        //sphere map 下标（-1 表示无）
        int32_t sphere_texture_index = -1;
        //sphere 模式（0 = 关闭、1 = 乘算、2 = 加算、3 = 子纹理）
        uint8_t sphere_mode = 0;
        //toon 引用类型（0 = 模型内 toon 贴图、1 = 共享 toon）
        uint8_t toon_flag = 0;
        //toon 索引（含义见 toon_flag）
        int32_t toon_index = -1;
        //备注
        std::string memo;
        //该材质对应的索引数量（3 的倍数）
        uint32_t face_vertex_count = 0;
    };

    /*
    PMX 骨骼
    position 已做 Z 取反与可选单位缩放；tail_bone / append_parent 等为 PMX 原下标（-1 表示无）。
    IK 数据一期保留（links 仅记录骨骼下标与限制存在性），不参与求值。
    */
    struct Pmx_Bone
    {
        //骨骼名
        std::string name;
        //骨骼英文名
        std::string name_english;
        //骨骼位置（已换算）
        float position[3] = { 0.0f, 0.0f, 0.0f };
        //父骨骼下标（-1 表示根）
        int32_t parent = -1;
        //变形层级
        int32_t layer = 0;
        //骨骼标志（PMX 原始位定义）
        uint16_t flags = 0;
        //尾部骨骼下标（-1 表示无；flags bit0 为真时有效）
        int32_t tail_bone = -1;
        //尾部偏移（flags bit0 为假时有效；已换算）
        float tail_position[3] = { 0.0f, 0.0f, 0.0f };
        //附加父骨骼下标（-1 表示无）
        int32_t append_parent = -1;
        //附加比率
        float append_ratio = 0.0f;
        //附加移动父骨骼下标（-1 表示无）
        int32_t append_move_parent = -1;
        //附加移动比率
        float append_move_ratio = 0.0f;
        //固定轴（flags 固定轴位为真时有效）
        float axis[3] = { 0.0f, 0.0f, 0.0f };
        //局部轴 X / Z（flags 局部轴位为真时有效）
        float local_x[3] = { 0.0f, 0.0f, 0.0f };
        float local_z[3] = { 0.0f, 0.0f, 0.0f };
        //外部父键（-1 表示无）
        int32_t external_parent = -1;
        //是否含 IK 数据
        bool has_ik = false;
        //IK 目标骨骼下标（-1 表示无）
        int32_t ik_target = -1;
        //IK 循环次数
        int32_t ik_loop = 0;
        //IK 限制角（弧度）
        float ik_limit = 0.0f;
        //IK 链骨骼下标集合
        std::vector<int32_t> ik_links;
    };

    //PMX 顶点 morph 偏移
    struct Pmx_Morph_Offset
    {
        //顶点下标
        uint32_t vertex_index = 0;
        //位置增量（已换算）
        float offset[3] = { 0.0f, 0.0f, 0.0f };
    };

    /*
    PMX 形态（一期仅保留顶点 morph）
    name / name_english 为原始名称；offsets 为顶点偏移集合（转换后同时写入 morph_targets）。
    */
    struct Pmx_Morph
    {
        //形态名
        std::string name;
        //形态英文名
        std::string name_english;
        //顶点偏移集合
        std::vector<Pmx_Morph_Offset> offsets;
    };

    //PMX 材质分段（索引区间与材质下标）
    struct Pmx_Section
    {
        //段起始索引（相对 indices 起点）
        uint32_t first_index = 0;
        //段索引数量
        uint32_t index_count = 0;
        //材质下标（-1 表示无材质）
        int32_t material = -1;
    };

    //PMX 网格数据
    struct Pmx_Mesh
    {
        //顶点集合
        std::vector<Pmx_Vertex> vertices;
        //索引集合（已反转绕序，按材质面顺序拼接）
        std::vector<uint32_t> indices;
        //材质分段集合
        std::vector<Pmx_Section> sections;
    };

    //PMX 资产（解析结果）
    struct Pmx_Asset
    {
        //模型名
        std::string name;
        //模型英文名
        std::string name_english;
        //注释
        std::string comment;
        //英文注释
        std::string comment_english;
        //附加 UV 数量（解析时跳过，仅记录）
        uint8_t additional_uv_count = 0;
        //网格
        Pmx_Mesh mesh;
        //材质集合
        std::vector<Pmx_Material> materials;
        //纹理相对路径集合（分隔符已统一为正斜杠）
        std::vector<std::string> textures;
        //骨骼集合
        std::vector<Pmx_Bone> bones;
        //顶点形态集合
        std::vector<Pmx_Morph> morphs;
        //形态目标集合（与 morphs 一一对应；供渲染层直接使用）
        std::vector<Morph_Target> morph_targets;
    };

    //PMX 加载选项
    struct Pmx_Load_Options
    {
        //单文件体量上限（字节；默认 256 MiB）
        uintmax_t file_size_limit = 256ull * 1024ull * 1024ull;
        //是否把 MMD 单位归一化为米（默认开启）
        bool normalize_units = true;
        //单位换算比例（normalize_units 为真时生效；默认 0.08 米 / MMD 单位）
        float unit_scale = 0.08f;
    };

    /*
    PMX 加载器
    load_file   —— 解析 .pmx 为 Pmx_Asset；
    load_memory —— 从内存字节解析（供测试与上层缓存复用）。
    失败返回假并清空输出。
    */
    class Pmx_Loader
    {
    public:
        //加载 PMX 文件
        static bool load_file(const std::string& path, Pmx_Asset& receiver,
            const Pmx_Load_Options& options = Pmx_Load_Options{});
        //从内存解析 PMX
        static bool load_memory(const uint8_t* data, size_t size, Pmx_Asset& receiver,
            const Pmx_Load_Options& options = Pmx_Load_Options{});
    };
}
