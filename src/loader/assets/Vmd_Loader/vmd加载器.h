#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"

/*
VMD 解析器（2026-12-18 新增）
本头 Vulkan-free：把 .vmd（Vocaloid Motion Data 0002 / 0001）解析为引擎自有的纯 CPU 动画数据；
不创建 GPU 资源、不做骨骼求值。

与 Pmx_Loader 配套：VMD 为 MMD 动作格式（左手 Y-up，30 FPS 帧号）；
解析阶段把帧号换算为秒（frame / 30），并对骨骼位置（Z 取反 ＋ 可选单位缩放）与
四元数（左手 → 右手反射换算为 (-x, -y, z, w)）做统一转换，使同一套坐标口径与 PMX 网格一致。
变形帧（morph）按名称与权重输出，供渲染层形态权重轨道使用。
相机 / 灯光 / 阴影 / IK 帧解析跳过（不进入运行时）。
任何失败（路径不可读 / 非 VMD / 体量超限 / 帧数据越界）一律返回假并清空输出。
*/
namespace SilverEngine
{
    /*
    VMD 骨骼关键帧
    position 已做 Z 取反与可选单位缩放；rotation 为 xyzw 四元数（已做手性换算）。
    frame 为原始 30 FPS 帧号，time 为换算后的秒（frame / 30）。
    */
    struct Vmd_Bone_Frame
    {
        //原始帧号（30 FPS）
        uint32_t frame = 0;
        //时间（秒）
        float time = 0.0f;
        //位置（三维；已换算）
        float position[3] = { 0.0f, 0.0f, 0.0f };
        //旋转（四元数 xyzw；已换算）
        float rotation[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    };

    //VMD 骨骼轨道（按骨骼名聚合，关键帧按帧号升序）
    struct Vmd_Bone_Track
    {
        //骨骼名（Shift-JIS 已转 UTF-8）
        std::string bone_name;
        //关键帧集合
        std::vector<Vmd_Bone_Frame> keys;
    };

    //VMD 形态关键帧
    struct Vmd_Morph_Frame
    {
        //原始帧号（30 FPS）
        uint32_t frame = 0;
        //时间（秒）
        float time = 0.0f;
        //形态权重（0..1）
        float weight = 0.0f;
    };

    //VMD 形态轨道（按形态名聚合，关键帧按帧号升序）
    struct Vmd_Morph_Track
    {
        //形态名（Shift-JIS 已转 UTF-8）
        std::string morph_name;
        //关键帧集合
        std::vector<Vmd_Morph_Frame> keys;
    };

    //VMD 资产（解析结果）
    struct Vmd_Asset
    {
        //模型名（Shift-JIS 已转 UTF-8）
        std::string model_name;
        //时长（秒；取全部关键帧最大时间）
        float duration = 0.0f;
        //骨骼轨道集合
        std::vector<Vmd_Bone_Track> bone_tracks;
        //形态轨道集合
        std::vector<Vmd_Morph_Track> morph_tracks;
    };

    //VMD 加载选项
    struct Vmd_Load_Options
    {
        //单文件体量上限（字节；默认 256 MiB）
        uintmax_t file_size_limit = 256ull * 1024ull * 1024ull;
        //是否把 MMD 单位归一化为米（默认开启）
        bool normalize_units = true;
        //单位换算比例（normalize_units 为真时生效；默认 0.08 米 / MMD 单位）
        float unit_scale = 0.08f;
    };

    /*
    VMD 加载器
    load_file   —— 解析 .vmd 为 Vmd_Asset；
    load_memory —— 从内存字节解析（供测试与上层缓存复用）。
    失败返回假并清空输出。
    */
    class Vmd_Loader
    {
    public:
        //加载 VMD 文件
        static bool load_file(const std::string& path, Vmd_Asset& receiver,
            const Vmd_Load_Options& options = Vmd_Load_Options{});
        //从内存解析 VMD
        static bool load_memory(const uint8_t* data, size_t size, Vmd_Asset& receiver,
            const Vmd_Load_Options& options = Vmd_Load_Options{});
    };
}
