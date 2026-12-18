//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//扩展格式（WebP / DDS / KTX2）探测与解码
#include "图像解码扩展.h"
//整文件读取
#include "src/detail/methods/文件路径可用性校验.h"
//资产文件哈希（复用本层资产元数据模块）
#include "src/asset/资产元数据.h"

/*
stb_image 实现（本层唯一定义 STB_IMAGE_IMPLEMENTATION 的编译单元）
第三方头自身的告警不属于本层代码问题。
*/
#define STB_IMAGE_IMPLEMENTATION
#pragma warning(push)
#pragma warning(disable : 4244 4456 4457 4996)
#include "external/stb/stb_image.h"
#pragma warning(pop)

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //整文件读取为字节集（空文件视为失败）
        bool image_bytes_read(const std::string& path_text, std::vector<unsigned char>& bytes)
        {
            //错误码
            error_code code;
            //读取失败
            if (!detail::file_read_whole(path_text, bytes, code))
                return false;
            //空文件无图像内容
            return !bytes.empty();
        }

        //字节集体量是否可交给 stb（stb 入参为 int）
        bool image_bytes_fit(const std::vector<unsigned char>& bytes)
        {
            return bytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max());
        }

        //失败原因写入（error 可为空）
        void error_set(std::string* error, const char* reason)
        {
            if (error)
                *error = reason != nullptr ? reason : "";
        }

        //从字节集解析图像信息（扩展格式优先，其余走 stb）
        bool image_info_from_memory(const uint8_t* data, size_t size, Texture_Image_Info& out,
            std::string* error)
        {
            //清零输出
            out = Texture_Image_Info{};
            //扩展格式（WebP / DDS / KTX2）
            if (image_detail::ext_format_detect(data, size))
                return image_detail::ext_probe(data, size, out, error);
            //stb 体量上限
            if (size > static_cast<size_t>(std::numeric_limits<int>::max()))
            {
                error_set(error, "图像体量超过解析上限");
                return false;
            }
            //文件头探测
            int width = 0;
            int height = 0;
            int channels = 0;
            if (!stbi_info_from_memory(data, static_cast<int>(size), &width, &height, &channels))
            {
                error_set(error, "图像格式无法识别");
                return false;
            }
            //尺寸 / 通道非法
            if (width <= 0 || height <= 0 || channels <= 0)
            {
                error_set(error, "图像尺寸或通道数非法");
                return false;
            }
            //写入信息
            out.width = static_cast<uint32_t>(width);
            out.height = static_cast<uint32_t>(height);
            out.channels = static_cast<uint32_t>(channels);
            //HDR 判定（Radiance 等 32 位浮点格式）
            out.is_hdr = stbi_is_hdr_from_memory(data, static_cast<int>(size)) != 0;
            out.bits_per_channel = out.is_hdr ? 32u : 8u;
            return true;
        }

        //单边尺寸上限检查（上限为 0 表示不限制）
        bool image_size_check(const Texture_Image_Info& info, uint32_t max_size,
            std::string* error)
        {
            //不限制
            if (max_size == 0)
                return true;
            //未超限
            if (info.width <= max_size && info.height <= max_size)
                return true;
            //写入超限原因
            if (error)
                *error = std::format("图像尺寸 {}×{} 超过上限 {}", info.width, info.height, max_size);
            return false;
        }

        /*
        等比盒式降采样（RGBA8）
        目标尺寸不大于源尺寸；逐目标像素对覆盖的源区域求平均，保持比例与透明通道。
        */
        void image_downscale_box(const uint8_t* source, uint32_t source_width, uint32_t source_height,
            uint8_t* target, uint32_t target_width, uint32_t target_height)
        {
            for (uint32_t y = 0; y < target_height; ++y)
            {
                //源行区间
                uint32_t y0 = static_cast<uint32_t>(static_cast<uint64_t>(y) * source_height / target_height);
                uint32_t y1 = static_cast<uint32_t>(static_cast<uint64_t>(y + 1) * source_height / target_height);
                if (y1 <= y0)
                    y1 = y0 + 1;
                if (y1 > source_height)
                    y1 = source_height;
                for (uint32_t x = 0; x < target_width; ++x)
                {
                    //源列区间
                    uint32_t x0 = static_cast<uint32_t>(static_cast<uint64_t>(x) * source_width / target_width);
                    uint32_t x1 = static_cast<uint32_t>(static_cast<uint64_t>(x + 1) * source_width / target_width);
                    if (x1 <= x0)
                        x1 = x0 + 1;
                    if (x1 > source_width)
                        x1 = source_width;
                    //区域累加
                    uint64_t sum[4] = { 0, 0, 0, 0 };
                    for (uint32_t sy = y0; sy < y1; ++sy)
                    {
                        const uint8_t* row = source + (static_cast<size_t>(sy) * source_width + x0) * 4u;
                        for (uint32_t sx = x0; sx < x1; ++sx)
                        {
                            sum[0] += row[0];
                            sum[1] += row[1];
                            sum[2] += row[2];
                            sum[3] += row[3];
                            row += 4;
                        }
                    }
                    const uint32_t count = (y1 - y0) * (x1 - x0);
                    uint8_t* destination = target + (static_cast<size_t>(y) * target_width + x) * 4u;
                    for (size_t channel = 0; channel < 4; ++channel)
                        destination[channel] = static_cast<uint8_t>((sum[channel] + count / 2) / count);
                }
            }
        }

        //图像解码核心（扩展格式 / stb 统一入口；可选超限降采样）
        bool image_decode_core(const uint8_t* data, size_t size, std::vector<uint8_t>& pixels_rgba8,
            Texture_Image_Info& out, std::string* error, uint32_t max_size, bool downscale)
        {
            pixels_rgba8.clear();
            out = Texture_Image_Info{};
            //空内存
            if (data == nullptr || size == 0)
            {
                error_set(error, "图像内存为空或体量超限");
                return false;
            }
            //文件头探测（含尺寸上限校验前信息）
            Texture_Image_Info info;
            if (!image_info_from_memory(data, size, info, error))
                return false;
            //超限策略：拒绝或等比降采样
            const bool oversize = max_size != 0 && (info.width > max_size || info.height > max_size);
            uint32_t target_width = info.width;
            uint32_t target_height = info.height;
            if (oversize)
            {
                //未启用降采样：直接拒绝
                if (!downscale)
                {
                    if (!image_size_check(info, max_size, error))
                        return false;
                }
                //等比缩放到上限内
                const float scale_width = static_cast<float>(max_size) / static_cast<float>(info.width);
                const float scale_height = static_cast<float>(max_size) / static_cast<float>(info.height);
                const float scale = scale_width < scale_height ? scale_width : scale_height;
                target_width = static_cast<uint32_t>(static_cast<float>(info.width) * scale + 0.5f);
                target_height = static_cast<uint32_t>(static_cast<float>(info.height) * scale + 0.5f);
                if (target_width == 0)
                    target_width = 1;
                if (target_height == 0)
                    target_height = 1;
                if (target_width > max_size)
                    target_width = max_size;
                if (target_height > max_size)
                    target_height = max_size;
            }

            //解码为 RGBA8
            std::vector<uint8_t> decoded;
            if (image_detail::ext_format_detect(data, size))
            {
                if (!image_detail::ext_decode(data, size, decoded, out, error))
                    return false;
            }
            else
            {
                //stb 路径（体量须在 int 内）
                if (size > static_cast<size_t>(std::numeric_limits<int>::max()))
                {
                    error_set(error, "图像体量超过解析上限");
                    return false;
                }
                int width = 0;
                int height = 0;
                int channels = 0;
                stbi_uc* loaded = stbi_load_from_memory(data, static_cast<int>(size),
                    &width, &height, &channels, 4);
                if (loaded == nullptr)
                {
                    error_set(error, stbi_failure_reason());
                    return false;
                }
                if (width <= 0 || height <= 0)
                {
                    stbi_image_free(loaded);
                    error_set(error, "解码尺寸非法");
                    return false;
                }
                const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
                decoded.assign(loaded, loaded + pixel_count);
                stbi_image_free(loaded);
                out = info;
                out.width = static_cast<uint32_t>(width);
                out.height = static_cast<uint32_t>(height);
                out.channels = static_cast<uint32_t>(channels);
            }

            //超限降采样（目标尺寸小于解码尺寸时）
            if (oversize && (out.width != target_width || out.height != target_height))
            {
                std::vector<uint8_t> scaled(static_cast<size_t>(target_width) * target_height * 4u);
                image_downscale_box(decoded.data(), out.width, out.height,
                    scaled.data(), target_width, target_height);
                pixels_rgba8 = std::move(scaled);
                out.width = target_width;
                out.height = target_height;
                out.channels = 4;
                out.bits_per_channel = 8;
            }
            else
                pixels_rgba8 = std::move(decoded);
            return true;
        }
    }

    //探测图像文件头
    bool texture_image_probe(const std::string& path_text, Texture_Image_Info& out)
    {
        //清零输出
        out = Texture_Image_Info{};
        //读取整文件
        std::vector<unsigned char> bytes;
        if (!image_bytes_read(path_text, bytes))
            return false;
        //解析文件头
        std::string error;
        return image_info_from_memory(bytes.data(), bytes.size(), out, &error);
    }

    //解码图像文件为 RGBA8
    bool texture_image_load(const std::string& path_text, std::vector<uint8_t>& pixels_rgba8,
        Texture_Image_Info& out, std::string* error, uint32_t max_size)
    {
        //读取整文件
        std::vector<unsigned char> bytes;
        if (!image_bytes_read(path_text, bytes))
        {
            pixels_rgba8.clear();
            out = Texture_Image_Info{};
            error_set(error, "图像文件不可读或为空");
            return false;
        }
        //统一核心（不降采样：超限拒绝）
        return image_decode_core(bytes.data(), bytes.size(), pixels_rgba8, out, error, max_size, false);
    }

    //解码内存图像为 RGBA8
    bool texture_image_load_memory(const uint8_t* bytes, size_t size,
        std::vector<uint8_t>& pixels_rgba8, Texture_Image_Info& out,
        std::string* error, uint32_t max_size)
    {
        return image_decode_core(bytes, size, pixels_rgba8, out, error, max_size, false);
    }

    //解码图像文件为 RGBA8（带降采样选项）
    bool texture_image_load_with_options(const std::string& path_text, std::vector<uint8_t>& pixels_rgba8,
        Texture_Image_Info& out, const Texture_Load_Options& options, std::string* error)
    {
        //读取整文件
        std::vector<unsigned char> bytes;
        if (!image_bytes_read(path_text, bytes))
        {
            pixels_rgba8.clear();
            out = Texture_Image_Info{};
            error_set(error, "图像文件不可读或为空");
            return false;
        }
        return image_decode_core(bytes.data(), bytes.size(), pixels_rgba8, out, error,
            options.max_size, options.downscale);
    }

    //解码内存图像为 RGBA8（带降采样选项）
    bool texture_image_load_memory_with_options(const uint8_t* bytes, size_t size,
        std::vector<uint8_t>& pixels_rgba8, Texture_Image_Info& out,
        const Texture_Load_Options& options, std::string* error)
    {
        return image_decode_core(bytes, size, pixels_rgba8, out, error,
            options.max_size, options.downscale);
    }

    //图像文件内容哈希
    bool texture_image_hash(const std::string& path_text, uint64_t& out)
    {
        return asset_file_hash(path_text, out);
    }
}
