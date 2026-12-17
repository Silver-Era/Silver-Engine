//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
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

        //从字节集解析图像信息
        bool image_info_from_memory(const std::vector<unsigned char>& bytes,
            Texture_Image_Info& out)
        {
            //清零输出
            out = Texture_Image_Info{};
            //体量超限无法解析
            if (!image_bytes_fit(bytes))
                return false;

            //文件头探测
            int width = 0;
            int height = 0;
            int channels = 0;
            if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                &width, &height, &channels))
                return false;
            //尺寸 / 通道非法
            if (width <= 0 || height <= 0 || channels <= 0)
                return false;

            //写入信息
            out.width = static_cast<uint32_t>(width);
            out.height = static_cast<uint32_t>(height);
            out.channels = static_cast<uint32_t>(channels);
            //HDR 判定（Radiance 等 32 位浮点格式）
            out.is_hdr = stbi_is_hdr_from_memory(bytes.data(), static_cast<int>(bytes.size())) != 0;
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

        //失败原因写入（error 可为空）
        void error_set(std::string* error, const char* reason)
        {
            if (error)
                *error = reason != nullptr ? reason : "";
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
        return image_info_from_memory(bytes, out);
    }

    //解码图像文件为 RGBA8
    bool texture_image_load(const std::string& path_text, std::vector<uint8_t>& pixels_rgba8,
        Texture_Image_Info& out, std::string* error, uint32_t max_size)
    {
        //清零输出
        pixels_rgba8.clear();
        out = Texture_Image_Info{};

        //读取整文件
        std::vector<unsigned char> bytes;
        if (!image_bytes_read(path_text, bytes))
        {
            error_set(error, "图像文件不可读或为空");
            return false;
        }

        //解析文件头并检查尺寸上限（先拦超限，避免大图解码占内存）
        Texture_Image_Info info;
        if (!image_info_from_memory(bytes, info))
        {
            error_set(error, "图像格式无法识别");
            return false;
        }
        if (!image_size_check(info, max_size, error))
            return false;

        //解码为 RGBA8（强制 4 通道）
        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc* decoded = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
            &width, &height, &channels, 4);
        //解码失败
        if (decoded == nullptr)
        {
            error_set(error, stbi_failure_reason());
            return false;
        }
        //尺寸非法（防御性校验）
        if (width <= 0 || height <= 0)
        {
            stbi_image_free(decoded);
            error_set(error, "解码尺寸非法");
            return false;
        }

        //复制像素并释放解码缓冲
        const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
        pixels_rgba8.assign(decoded, decoded + pixel_count);
        stbi_image_free(decoded);

        //写出信息（以实际解码尺寸为准）
        out = info;
        out.width = static_cast<uint32_t>(width);
        out.height = static_cast<uint32_t>(height);
        out.channels = static_cast<uint32_t>(channels);
        return true;
    }

    //解码内存图像为 RGBA8
    bool texture_image_load_memory(const uint8_t* bytes, size_t size,
        std::vector<uint8_t>& pixels_rgba8, Texture_Image_Info& out,
        std::string* error, uint32_t max_size)
    {
        //清零输出
        pixels_rgba8.clear();
        out = Texture_Image_Info{};
        //空内存或超 int 体量
        if (bytes == nullptr || size == 0 || size > static_cast<size_t>(std::numeric_limits<int>::max()))
        {
            error_set(error, "图像内存为空或体量超限");
            return false;
        }
        //文件头探测
        int width = 0;
        int height = 0;
        int channels = 0;
        if (!stbi_info_from_memory(bytes, static_cast<int>(size), &width, &height, &channels))
        {
            error_set(error, "图像格式无法识别");
            return false;
        }
        if (width <= 0 || height <= 0 || channels <= 0)
        {
            error_set(error, "图像尺寸或通道数非法");
            return false;
        }
        //构造信息并检查尺寸上限
        Texture_Image_Info info;
        info.width = static_cast<uint32_t>(width);
        info.height = static_cast<uint32_t>(height);
        info.channels = static_cast<uint32_t>(channels);
        info.is_hdr = stbi_is_hdr_from_memory(bytes, static_cast<int>(size)) != 0;
        info.bits_per_channel = info.is_hdr ? 32u : 8u;
        if (!image_size_check(info, max_size, error))
            return false;
        //解码为 RGBA8
        stbi_uc* decoded = stbi_load_from_memory(bytes, static_cast<int>(size),
            &width, &height, &channels, 4);
        if (decoded == nullptr)
        {
            error_set(error, stbi_failure_reason());
            return false;
        }
        if (width <= 0 || height <= 0)
        {
            stbi_image_free(decoded);
            error_set(error, "解码尺寸非法");
            return false;
        }
        //复制像素并释放解码缓冲
        const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
        pixels_rgba8.assign(decoded, decoded + pixel_count);
        stbi_image_free(decoded);
        //写出实际尺寸
        out = info;
        out.width = static_cast<uint32_t>(width);
        out.height = static_cast<uint32_t>(height);
        out.channels = static_cast<uint32_t>(channels);
        return true;
    }

    //图像文件内容哈希
    bool texture_image_hash(const std::string& path_text, uint64_t& out)
    {
        return asset_file_hash(path_text, out);
    }
}
