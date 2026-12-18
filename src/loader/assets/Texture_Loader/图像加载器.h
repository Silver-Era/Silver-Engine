#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"

/*
图像加载器（资产导入及管理系统 · 一期）
本头 Vulkan-free：只把图像文件探测 / 解码为 CPU 侧 RGBA8 与尺寸信息，
不做 GPU 上传、不生成 mip；供系统层导入器做纹理深度校验。
唯一实现单元为 `core/图像加载器.cpp`（stb_image 实现所在处）。
*/
namespace SilverEngine
{
    //图像信息
    struct Texture_Image_Info
    {
        //宽度（像素）
        uint32_t width = 0;
        //高度（像素）
        uint32_t height = 0;
        //源通道数（stb 报告的原始通道数）
        uint32_t channels = 0;
        //每通道位深（stb 统一解码为 8 位；HDR 为 32 位浮点）
        uint32_t bits_per_channel = 8;
        //是否 HDR（Radiance 等）
        bool is_hdr = false;
    };

    /*
    探测图像文件头
    只解析文件头，不分配像素；文件不可读 / 为空 / 无法识别返回假并清空输出。
    */
    bool texture_image_probe(const std::string& path, Texture_Image_Info& out);

    /*
    解码图像文件为 RGBA8
    pixels_rgba8 为逐行紧排的 RGBA 字节（宽 × 高 × 4）；
    max_size 为单边尺寸上限（超限拒绝，避免超大图占用内存）；
    error 可为空，失败时写入原因文本；失败清空输出。
    */
    bool texture_image_load(const std::string& path, std::vector<uint8_t>& pixels_rgba8,
        Texture_Image_Info& out, std::string* error = nullptr, uint32_t max_size = 16384);

    /*
    解码内存图像为 RGBA8（2026-12-16 新增）
    语义同 texture_image_load：输入为编码后的图像字节（PNG / JPG / BMP / TGA / HDR 等）；
    供内嵌贴图（FBX 内嵌图像 / glTF bufferView）解码使用；失败清空输出。
    */
    bool texture_image_load_memory(const uint8_t* bytes, size_t size,
        std::vector<uint8_t>& pixels_rgba8, Texture_Image_Info& out,
        std::string* error = nullptr, uint32_t max_size = 16384);

    /*
    图像加载选项（2026-12-18 新增）
    max_size：单边尺寸上限（0 = 不限制）；
    downscale：超限时是否做 CPU 侧等比盒式降采样（false = 拒绝，true = 缩小到上限内并保持比例）。
    */
    struct Texture_Load_Options
    {
        //单边尺寸上限（0 = 不限制）
        uint32_t max_size = 16384;
        //是否对超限图像做 CPU 侧等比降采样
        bool downscale = false;
    };

    //解码图像文件为 RGBA8（带降采样选项）
    bool texture_image_load_with_options(const std::string& path, std::vector<uint8_t>& pixels_rgba8,
        Texture_Image_Info& out, const Texture_Load_Options& options, std::string* error = nullptr);

    //解码内存图像为 RGBA8（带降采样选项）
    bool texture_image_load_memory_with_options(const uint8_t* bytes, size_t size,
        std::vector<uint8_t>& pixels_rgba8, Texture_Image_Info& out,
        const Texture_Load_Options& options, std::string* error = nullptr);

    //图像文件内容哈希（整文件字节 FNV-1a 64；读取失败返回假）
    bool texture_image_hash(const std::string& path, uint64_t& out);
}
