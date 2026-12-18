//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//扩展解码声明
#include "图像解码扩展.h"
//WebP 解码器（libwebp 解码子集，仅取解码 API）
#include "webp/decode.h"
//BCn 解码器（单头；本编译单元定义实现）
#define BCDEC_IMPLEMENTATION
#include "external/bcdec/bcdec.h"
//Basis Universal 转码器（KTX2 容器 ＋ ETC1S / UASTC 转码）
#include "external/basisu/transcoder/basisu_transcoder.h"

namespace SilverEngine
{
    namespace image_detail
    {
        namespace
        {
            //失败原因写入（error 可为空）
            void ext_error_set(std::string* error, const char* reason)
            {
                if (error != nullptr)
                    *error = reason != nullptr ? reason : "";
            }

            //小端 16 位读取
            uint16_t read_u16le(const uint8_t* data)
            {
                return static_cast<uint16_t>(data[0] | (static_cast<uint16_t>(data[1]) << 8));
            }

            //小端 32 位读取
            uint32_t read_u32le(const uint8_t* data)
            {
                return static_cast<uint32_t>(data[0])
                    | (static_cast<uint32_t>(data[1]) << 8)
                    | (static_cast<uint32_t>(data[2]) << 16)
                    | (static_cast<uint32_t>(data[3]) << 24);
            }

            //小端 64 位读取
            uint64_t read_u64le(const uint8_t* data)
            {
                return static_cast<uint64_t>(read_u32le(data))
                    | (static_cast<uint64_t>(read_u32le(data + 4)) << 32);
            }

            //魔数判定：WebP（RIFF + WEBP）
            bool webp_magic(const uint8_t* bytes, size_t size)
            {
                return size >= 12 && memcmp(bytes, "RIFF", 4) == 0 && memcmp(bytes + 8, "WEBP", 4) == 0;
            }

            //魔数判定：DDS
            bool dds_magic(const uint8_t* bytes, size_t size)
            {
                return size >= 128 && memcmp(bytes, "DDS ", 4) == 0;
            }

            //魔数判定：KTX2（12 字节标识符）
            bool ktx2_magic(const uint8_t* bytes, size_t size)
            {
                static const uint8_t identifier[12] = {
                    0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A };
                return size >= 80 && memcmp(bytes, identifier, 12) == 0;
            }

            //WebP 探测（只解析文件头）
            bool webp_probe(const uint8_t* bytes, size_t size, Texture_Image_Info& out, std::string* error)
            {
                int width = 0;
                int height = 0;
                if (!WebPGetInfo(bytes, size, &width, &height) || width <= 0 || height <= 0)
                {
                    ext_error_set(error, "WebP 文件头解析失败");
                    return false;
                }
                out.width = static_cast<uint32_t>(width);
                out.height = static_cast<uint32_t>(height);
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }

            //WebP 解码（统一输出 RGBA8）
            bool webp_decode(const uint8_t* bytes, size_t size, std::vector<uint8_t>& pixels,
                Texture_Image_Info& out, std::string* error)
            {
                int width = 0;
                int height = 0;
                uint8_t* decoded = WebPDecodeRGBA(bytes, size, &width, &height);
                if (decoded == nullptr || width <= 0 || height <= 0)
                {
                    if (decoded != nullptr)
                        WebPFree(decoded);
                    ext_error_set(error, "WebP 解码失败");
                    return false;
                }
                const size_t byte_count = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
                pixels.assign(decoded, decoded + byte_count);
                WebPFree(decoded);
                out.width = static_cast<uint32_t>(width);
                out.height = static_cast<uint32_t>(height);
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }

            //DDS BCn 压缩格式枚举
            enum class Bcn_Format : uint8_t
            {
                None = 0,
                Bc1 = 1,
                Bc2 = 2,
                Bc3 = 3,
                Bc4 = 4,
                Bc5 = 5,
                Bc7 = 6,
            };

            //DDS 文件头解析结果
            struct Dds_Info
            {
                uint32_t width = 0;
                uint32_t height = 0;
                uint32_t data_offset = 0;
                Bcn_Format format = Bcn_Format::None;
            };

            //DDS 文件头解析（四字符码 ＋ DX10 扩展头）
            bool dds_parse(const uint8_t* bytes, size_t size, Dds_Info& out, std::string* error)
            {
                if (!dds_magic(bytes, size) || read_u32le(bytes + 4) != 124)
                {
                    ext_error_set(error, "DDS 文件头非法");
                    return false;
                }
                out.height = read_u32le(bytes + 12);
                out.width = read_u32le(bytes + 16);
                if (out.width == 0 || out.height == 0 || out.width > 65536 || out.height > 65536)
                {
                    ext_error_set(error, "DDS 尺寸非法");
                    return false;
                }
                //像素格式标志（DDPF_FOURCC = 0x4）
                const uint32_t pixel_flags = read_u32le(bytes + 80);
                const char* four_cc = reinterpret_cast<const char*>(bytes + 84);
                if ((pixel_flags & 0x4u) == 0)
                {
                    ext_error_set(error, "DDS 仅支持 BCn 压缩格式");
                    return false;
                }
                out.data_offset = 128;
                if (memcmp(four_cc, "DX10", 4) == 0)
                {
                    if (size < 148)
                    {
                        ext_error_set(error, "DDS DX10 扩展头缺失");
                        return false;
                    }
                    const uint32_t dxgi_format = read_u32le(bytes + 128);
                    out.data_offset = 148;
                    switch (dxgi_format)
                    {
                    case 70: case 71: case 72: out.format = Bcn_Format::Bc1; break;
                    case 73: case 74: case 75: out.format = Bcn_Format::Bc2; break;
                    case 76: case 77: case 78: out.format = Bcn_Format::Bc3; break;
                    case 79: case 80: case 81: out.format = Bcn_Format::Bc4; break;
                    case 82: case 83: case 84: out.format = Bcn_Format::Bc5; break;
                    case 97: case 98: case 99: out.format = Bcn_Format::Bc7; break;
                    default:
                        ext_error_set(error, "DDS DXGI 格式不支持");
                        return false;
                    }
                    return true;
                }
                //旧式四字符码
                if (memcmp(four_cc, "DXT1", 4) == 0)
                    out.format = Bcn_Format::Bc1;
                else if (memcmp(four_cc, "DXT3", 4) == 0)
                    out.format = Bcn_Format::Bc2;
                else if (memcmp(four_cc, "DXT5", 4) == 0)
                    out.format = Bcn_Format::Bc3;
                else if (memcmp(four_cc, "ATI1", 4) == 0 || memcmp(four_cc, "BC4U", 4) == 0)
                    out.format = Bcn_Format::Bc4;
                else if (memcmp(four_cc, "ATI2", 4) == 0 || memcmp(four_cc, "BC5U", 4) == 0)
                    out.format = Bcn_Format::Bc5;
                else
                {
                    ext_error_set(error, "DDS 四字符码不支持");
                    return false;
                }
                return true;
            }

            //DDS 探测
            bool dds_probe(const uint8_t* bytes, size_t size, Texture_Image_Info& out, std::string* error)
            {
                Dds_Info info;
                if (!dds_parse(bytes, size, info, error))
                    return false;
                out.width = info.width;
                out.height = info.height;
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }

            //DDS 解码（逐 4×4 块解码到临时缓冲后裁剪写回）
            bool dds_decode(const uint8_t* bytes, size_t size, std::vector<uint8_t>& pixels,
                Texture_Image_Info& out, std::string* error)
            {
                Dds_Info info;
                if (!dds_parse(bytes, size, info, error))
                    return false;
                const uint32_t block_bytes = (info.format == Bcn_Format::Bc1 || info.format == Bcn_Format::Bc4) ? 8u : 16u;
                const uint32_t blocks_x = (info.width + 3u) / 4u;
                const uint32_t blocks_y = (info.height + 3u) / 4u;
                const uint64_t required = static_cast<uint64_t>(blocks_x) * blocks_y * block_bytes;
                if (static_cast<uint64_t>(info.data_offset) + required > static_cast<uint64_t>(size))
                {
                    ext_error_set(error, "DDS 数据越界");
                    return false;
                }
                pixels.assign(static_cast<size_t>(info.width) * info.height * 4u, 0);
                //临时块缓冲（4×4 RGBA8 / R8 / RG8）
                uint8_t block_rgba[64] = {};
                uint8_t block_r[16] = {};
                uint8_t block_rg[32] = {};
                const uint8_t* cursor = bytes + info.data_offset;
                for (uint32_t block_y = 0; block_y < blocks_y; ++block_y)
                {
                    for (uint32_t block_x = 0; block_x < blocks_x; ++block_x)
                    {
                        const uint8_t* block = cursor + (static_cast<size_t>(block_y) * blocks_x + block_x) * block_bytes;
                        //按格式解码到临时块
                        if (info.format == Bcn_Format::Bc1)
                            bcdec_bc1(block, block_rgba, 16);
                        else if (info.format == Bcn_Format::Bc2)
                            bcdec_bc2(block, block_rgba, 16);
                        else if (info.format == Bcn_Format::Bc3)
                            bcdec_bc3(block, block_rgba, 16);
                        else if (info.format == Bcn_Format::Bc7)
                            bcdec_bc7(block, block_rgba, 16);
                        else if (info.format == Bcn_Format::Bc4)
                            bcdec_bc4(block, block_r, 4);
                        else
                            bcdec_bc5(block, block_rg, 8);
                        //写回有效像素（裁剪到图像边界）
                        for (uint32_t local_y = 0; local_y < 4; ++local_y)
                        {
                            const uint32_t dest_y = block_y * 4 + local_y;
                            if (dest_y >= info.height)
                                break;
                            for (uint32_t local_x = 0; local_x < 4; ++local_x)
                            {
                                const uint32_t dest_x = block_x * 4 + local_x;
                                if (dest_x >= info.width)
                                    break;
                                uint8_t* dest = pixels.data()
                                    + (static_cast<size_t>(dest_y) * info.width + dest_x) * 4u;
                                const size_t local = local_y * 4 + local_x;
                                if (info.format == Bcn_Format::Bc4)
                                {
                                    //BC4 单通道：灰度展开到 RGB
                                    const uint8_t value = block_r[local];
                                    dest[0] = value;
                                    dest[1] = value;
                                    dest[2] = value;
                                    dest[3] = 255;
                                }
                                else if (info.format == Bcn_Format::Bc5)
                                {
                                    //BC5 双通道：R / G 写入，B 置 0
                                    dest[0] = block_rg[local * 2];
                                    dest[1] = block_rg[local * 2 + 1];
                                    dest[2] = 0;
                                    dest[3] = 255;
                                }
                                else
                                {
                                    for (uint32_t channel = 0; channel < 4; ++channel)
                                        dest[channel] = block_rgba[local * 4 + channel];
                                }
                            }
                        }
                    }
                }
                out.width = info.width;
                out.height = info.height;
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }

            //KTX2 探测（解析 80 字节文件头）
            bool ktx2_probe(const uint8_t* bytes, size_t size, Texture_Image_Info& out, std::string* error)
            {
                if (!ktx2_magic(bytes, size))
                {
                    ext_error_set(error, "KTX2 文件头非法");
                    return false;
                }
                const uint32_t width = read_u32le(bytes + 20);
                const uint32_t height = read_u32le(bytes + 24);
                if (width == 0 || height == 0 || width > 65536 || height > 65536)
                {
                    ext_error_set(error, "KTX2 尺寸非法");
                    return false;
                }
                out.width = width;
                out.height = height;
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }

            //KTX2 解码（未压缩 RGBA8 / BGRA8 ＋ Basis ETC1S / UASTC）
            bool ktx2_decode(const uint8_t* bytes, size_t size, std::vector<uint8_t>& pixels,
                Texture_Image_Info& out, std::string* error)
            {
                if (!ktx2_magic(bytes, size))
                {
                    ext_error_set(error, "KTX2 文件头非法");
                    return false;
                }
                const uint32_t vk_format = read_u32le(bytes + 12);
                const uint32_t type_size = read_u32le(bytes + 16);
                const uint32_t width = read_u32le(bytes + 20);
                const uint32_t height = read_u32le(bytes + 24);
                const uint32_t depth = read_u32le(bytes + 28);
                const uint32_t layer_count = read_u32le(bytes + 32);
                const uint32_t face_count = read_u32le(bytes + 36);
                const uint32_t level_count = read_u32le(bytes + 40);
                const uint32_t supercompression = read_u32le(bytes + 44);
                if (width == 0 || height == 0 || width > 65536 || height > 65536 || level_count == 0)
                {
                    ext_error_set(error, "KTX2 尺寸或层级非法");
                    return false;
                }
                //只支持 2D 单面单层基础层
                if (face_count != 1 || (layer_count != 0 && layer_count != 1) || (depth != 0 && depth != 1))
                {
                    ext_error_set(error, "KTX2 仅支持 2D 单层单面纹理");
                    return false;
                }
                //未压缩路径（R8G8B8A8 / B8G8R8A8）
                const bool rgba_unorm = vk_format == 37 || vk_format == 43;
                const bool bgra_unorm = vk_format == 44 || vk_format == 50;
                if (rgba_unorm || bgra_unorm)
                {
                    if (supercompression != 0 || type_size != 1)
                    {
                        ext_error_set(error, "KTX2 未压缩路径不支持超压缩或非 8 位类型");
                        return false;
                    }
                    const uint64_t byte_offset = read_u64le(bytes + 80);
                    const uint64_t byte_length = read_u64le(bytes + 88);
                    const uint64_t required = static_cast<uint64_t>(width) * height * 4u;
                    if (byte_length < required || byte_offset + required > static_cast<uint64_t>(size))
                    {
                        ext_error_set(error, "KTX2 未压缩数据越界");
                        return false;
                    }
                    pixels.resize(static_cast<size_t>(required));
                    memcpy(pixels.data(), bytes + byte_offset, static_cast<size_t>(required));
                    //BGRA 交换为 RGBA
                    if (bgra_unorm)
                    {
                        for (size_t index = 0; index + 3 < pixels.size(); index += 4)
                            std::swap(pixels[index], pixels[index + 2]);
                    }
                    out.width = width;
                    out.height = height;
                    out.channels = 4;
                    out.bits_per_channel = 8;
                    out.is_hdr = false;
                    return true;
                }
                //Basis 压缩路径（vkFormat = VK_FORMAT_UNDEFINED）
                if (vk_format != 0)
                {
                    ext_error_set(error, "KTX2 vkFormat 不支持");
                    return false;
                }
                //转码器全局表只初始化一次
                static std::once_flag init_once;
                std::call_once(init_once, []()
                {
                    basist::basisu_transcoder_init();
                });
                basist::ktx2_transcoder transcoder;
                if (!transcoder.init(bytes, static_cast<uint32_t>(size)))
                {
                    ext_error_set(error, "KTX2 容器解析失败");
                    return false;
                }
                if (transcoder.get_width() != width || transcoder.get_height() != height
                    || transcoder.get_faces() != 1 || transcoder.get_layers() > 1)
                {
                    ext_error_set(error, "KTX2 转码参数不一致");
                    return false;
                }
                if (!transcoder.is_ldr())
                {
                    ext_error_set(error, "KTX2 HDR 纹理暂不支持");
                    return false;
                }
                if (!transcoder.start_transcoding())
                {
                    ext_error_set(error, "KTX2 起始转码失败（可能为未启用的 Zstd 超压缩）");
                    return false;
                }
                pixels.resize(static_cast<size_t>(width) * height * 4u);
                if (!transcoder.transcode_image_level(0, 0, 0, pixels.data(), width * height,
                    basist::transcoder_texture_format::cTFRGBA32, 0, width, height))
                {
                    ext_error_set(error, "KTX2 图像转码失败");
                    pixels.clear();
                    return false;
                }
                out.width = width;
                out.height = height;
                out.channels = 4;
                out.bits_per_channel = 8;
                out.is_hdr = false;
                return true;
            }
        }

        //是否属于扩展格式
        bool ext_format_detect(const uint8_t* bytes, size_t size)
        {
            if (bytes == nullptr || size == 0)
                return false;
            return webp_magic(bytes, size) || dds_magic(bytes, size) || ktx2_magic(bytes, size);
        }

        //扩展格式探测
        bool ext_probe(const uint8_t* bytes, size_t size, Texture_Image_Info& out, std::string* error)
        {
            out = Texture_Image_Info{};
            if (webp_magic(bytes, size))
                return webp_probe(bytes, size, out, error);
            if (dds_magic(bytes, size))
                return dds_probe(bytes, size, out, error);
            if (ktx2_magic(bytes, size))
                return ktx2_probe(bytes, size, out, error);
            ext_error_set(error, "扩展图像格式无法识别");
            return false;
        }

        //扩展格式解码
        bool ext_decode(const uint8_t* bytes, size_t size, std::vector<uint8_t>& pixels_rgba8,
            Texture_Image_Info& out, std::string* error)
        {
            pixels_rgba8.clear();
            out = Texture_Image_Info{};
            if (webp_magic(bytes, size))
                return webp_decode(bytes, size, pixels_rgba8, out, error);
            if (dds_magic(bytes, size))
                return dds_decode(bytes, size, pixels_rgba8, out, error);
            if (ktx2_magic(bytes, size))
                return ktx2_decode(bytes, size, pixels_rgba8, out, error);
            ext_error_set(error, "扩展图像格式无法识别");
            return false;
        }
    }
}
