//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//路径字符串转换（UTF-8 ↔ 文件系统路径）
#include "src/detail/methods/路径字符串转换.h"
//文件路径校验、体量获取与整文件读取
#include "src/detail/methods/文件路径可用性校验.h"
//日志系统
#include "src/log/日志系统运行包.h"
//Windows 多字节编码转换（Shift-JIS 名称解码）
#if defined(_WIN32)
//禁止 windows.h 定义 min / max 宏，避免污染标准库
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //二进制游标读取器（带边界检查；任一越界读取置失败标志）
        class Reader
        {
        public:
            //绑定原始字节与长度
            Reader(const uint8_t* data, size_t size)
                : data_(data), size_(size)
            {
            }

            //读取状态
            bool ok(void) const
            {
                return ok_;
            }

            //剩余字节数
            size_t remaining(void) const
            {
                return ok_ ? size_ - position_ : 0;
            }

            //标记读取失败
            void fail(void)
            {
                ok_ = false;
            }

            //读取定长字节
            bool read_bytes(void* out, size_t count)
            {
                //若读取状态已失败或越界
                if (!ok_ || count > size_ - position_)
                {
                    ok_ = false;
                    return false;
                }
                memcpy(out, data_ + position_, count);
                position_ += count;
                return true;
            }

            //跳过定长字节
            bool skip(size_t count)
            {
                //若读取状态已失败或越界
                if (!ok_ || count > size_ - position_)
                {
                    ok_ = false;
                    return false;
                }
                position_ += count;
                return true;
            }

            //读取无符号 32 位
            uint32_t u32(void)
            {
                uint32_t value = 0;
                read_bytes(&value, sizeof(value));
                return value;
            }

            //读取 32 位浮点
            float f32(void)
            {
                float value = 0.0f;
                read_bytes(&value, sizeof(value));
                return value;
            }

            //读取连续浮点数组
            bool f32_array(float* out, size_t count)
            {
                return read_bytes(out, count * sizeof(float));
            }

        private:
            //原始字节基址
            const uint8_t* data_ = nullptr;
            //字节总长度
            size_t size_ = 0;
            //当前游标
            size_t position_ = 0;
            //读取状态
            bool ok_ = true;
        };

        //追加一个 Unicode 码点到 UTF-8 字符串
        void utf8_append(string& out, uint32_t code)
        {
            //单字节
            if (code <= 0x7F)
            {
                out.push_back(static_cast<char>(code));
                return;
            }
            //双字节
            if (code <= 0x7FF)
            {
                out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                return;
            }
            //三字节
            if (code <= 0xFFFF)
            {
                out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                return;
            }
            //四字节
            out.push_back(static_cast<char>(0xF0 | (code >> 18)));
            out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }

        /*
        Shift-JIS 定长名称字段转 UTF-8
        截断到首个 NUL 字节；非 Windows 平台原样拷贝字节（仅保证不崩溃）。
        */
        string shift_jis_to_utf8(const uint8_t* bytes, size_t count)
        {
            //截断到首个 NUL
            size_t length = 0;
            while (length < count && bytes[length] != 0)
                length += 1;
            if (length == 0)
                return string();
#if defined(_WIN32)
            //先转换为 UTF-16
            const int wide_length = MultiByteToWideChar(932, 0,
                reinterpret_cast<const char*>(bytes), static_cast<int>(length), nullptr, 0);
            if (wide_length <= 0)
                return string(reinterpret_cast<const char*>(bytes), length);
            vector<wchar_t> wide(static_cast<size_t>(wide_length));
            MultiByteToWideChar(932, 0, reinterpret_cast<const char*>(bytes),
                static_cast<int>(length), wide.data(), wide_length);
            //UTF-16 转 UTF-8（含代理对处理）
            string out;
            for (size_t index = 0; index < wide.size(); ++index)
            {
                uint32_t code = static_cast<uint32_t>(wide[index]);
                if (code >= 0xD800 && code <= 0xDBFF && index + 1 < wide.size())
                {
                    const uint32_t low = static_cast<uint32_t>(wide[index + 1]);
                    if (low >= 0xDC00 && low <= 0xDFFF)
                    {
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        index += 1;
                    }
                }
                if (code >= 0xD800 && code <= 0xDFFF)
                    code = 0xFFFD;
                utf8_append(out, code);
            }
            return out;
#else
            return string(reinterpret_cast<const char*>(bytes), length);
#endif
        }

        //解析失败统一日志
        bool parse_failed(const string& reason)
        {
            logger.warn("Vmd_Loader::解析失败：{}", reason);
            return false;
        }

        //关键帧排序并合并重复帧（同帧保留后出现者）
        template<typename Frame_Type>
        void frames_sort_unique(vector<Frame_Type>& frames)
        {
            std::stable_sort(frames.begin(), frames.end(),
                [](const Frame_Type& left, const Frame_Type& right)
                {
                    return left.frame < right.frame;
                });
            //同帧去重（保留最后一次写入）
            size_t write = 0;
            for (size_t read = 0; read < frames.size(); ++read)
            {
                if (write > 0 && frames[write - 1].frame == frames[read].frame)
                    frames[write - 1] = frames[read];
                else
                {
                    if (write != read)
                        frames[write] = frames[read];
                    write += 1;
                }
            }
            frames.resize(write);
        }
    }

    //从内存解析 VMD
    bool Vmd_Loader::load_memory(const uint8_t* data, size_t size, Vmd_Asset& receiver,
        const Vmd_Load_Options& options)
    {
        //先清空输出（任何失败路径都保持空）
        receiver = Vmd_Asset{};
        //空指针 / 过短（头部 30 ＋ 模型名 10 ＋ 骨骼帧数 4 ＋ 形态帧数 4）
        if (data == nullptr || size < 48)
            return parse_failed("数据为空或过短");
        //体量上限
        if (size > options.file_size_limit)
            return parse_failed("文件体量超过上限");

        //单位换算比例（非法值回落 1）
        float scale = 1.0f;
        if (options.normalize_units)
        {
            scale = (std::isfinite(options.unit_scale) && options.unit_scale > 0.0f)
                ? options.unit_scale : 1.0f;
        }

        //头部 30 字节（魔数 ＋ 版本）
        if (memcmp(data, "Vocaloid Motion Data", 20) != 0)
            return parse_failed("文件头不是 Vocaloid Motion Data");
        //版本判定（头部 20 字节固定前缀后为 " 0002" 或 " file"；0002 模型名 20 字节、0001 模型名 10 字节）
        int model_name_size = 0;
        if (memcmp(data + 20, " 0002", 5) == 0)
            model_name_size = 20;
        else if (memcmp(data + 20, " file", 5) == 0)
            model_name_size = 10;
        else
            return parse_failed("VMD 版本不支持");

        Reader reader(data, size);
        //头部 30 字节
        reader.skip(30);
        //模型名
        vector<uint8_t> model_name_bytes(static_cast<size_t>(model_name_size));
        if (!reader.read_bytes(model_name_bytes.data(), model_name_bytes.size()))
            return parse_failed("模型名读取越界");

        Vmd_Asset result;
        result.model_name = shift_jis_to_utf8(model_name_bytes.data(), model_name_bytes.size());
        uint32_t max_frame = 0;

        //骨骼帧
        const uint32_t bone_frame_count = reader.u32();
        if (!reader.ok() || bone_frame_count > 10000000u)
            return parse_failed("骨骼帧数量非法");
        unordered_map<string, size_t> bone_track_index;
        for (uint32_t index = 0; index < bone_frame_count; ++index)
        {
            //骨骼名（15 字节 Shift-JIS）
            uint8_t name_bytes[15] = {};
            if (!reader.read_bytes(name_bytes, sizeof(name_bytes)))
                return parse_failed("骨骼帧名称读取越界");
            const uint32_t frame = reader.u32();
            float raw_position[3] = {};
            float raw_rotation[4] = {};
            reader.f32_array(raw_position, 3);
            reader.f32_array(raw_rotation, 4);
            //插值曲线 64 字节（一期线性采样，跳过）
            if (!reader.skip(64))
                return parse_failed("骨骼帧读取越界");
            const string bone_name = shift_jis_to_utf8(name_bytes, sizeof(name_bytes));
            //按骨骼名聚合轨道
            size_t track_index = 0;
            auto found = bone_track_index.find(bone_name);
            if (found == bone_track_index.end())
            {
                track_index = result.bone_tracks.size();
                Vmd_Bone_Track track;
                track.bone_name = bone_name;
                result.bone_tracks.push_back(std::move(track));
                bone_track_index.emplace(bone_name, track_index);
            }
            else
                track_index = found->second;
            Vmd_Bone_Frame bone_frame;
            bone_frame.frame = frame;
            bone_frame.time = static_cast<float>(frame) / 30.0f;
            //位置换算（Z 取反 ＋ 单位缩放）
            bone_frame.position[0] = raw_position[0] * scale;
            bone_frame.position[1] = raw_position[1] * scale;
            bone_frame.position[2] = -raw_position[2] * scale;
            //四元数换算（左手 → 右手：(-x, -y, z, w)）
            bone_frame.rotation[0] = -raw_rotation[0];
            bone_frame.rotation[1] = -raw_rotation[1];
            bone_frame.rotation[2] = raw_rotation[2];
            bone_frame.rotation[3] = raw_rotation[3];
            result.bone_tracks[track_index].keys.push_back(bone_frame);
            if (frame > max_frame)
                max_frame = frame;
        }

        //形态帧
        const uint32_t morph_frame_count = reader.u32();
        if (!reader.ok() || morph_frame_count > 10000000u)
            return parse_failed("形态帧数量非法");
        unordered_map<string, size_t> morph_track_index;
        for (uint32_t index = 0; index < morph_frame_count; ++index)
        {
            //形态名（15 字节 Shift-JIS）
            uint8_t name_bytes[15] = {};
            if (!reader.read_bytes(name_bytes, sizeof(name_bytes)))
                return parse_failed("形态帧名称读取越界");
            const uint32_t frame = reader.u32();
            const float weight = reader.f32();
            if (!reader.ok())
                return parse_failed("形态帧读取越界");
            const string morph_name = shift_jis_to_utf8(name_bytes, sizeof(name_bytes));
            //按形态名聚合轨道
            size_t track_index = 0;
            auto found = morph_track_index.find(morph_name);
            if (found == morph_track_index.end())
            {
                track_index = result.morph_tracks.size();
                Vmd_Morph_Track track;
                track.morph_name = morph_name;
                result.morph_tracks.push_back(std::move(track));
                morph_track_index.emplace(morph_name, track_index);
            }
            else
                track_index = found->second;
            Vmd_Morph_Frame morph_frame;
            morph_frame.frame = frame;
            morph_frame.time = static_cast<float>(frame) / 30.0f;
            morph_frame.weight = weight;
            result.morph_tracks[track_index].keys.push_back(morph_frame);
            if (frame > max_frame)
                max_frame = frame;
        }

        //各轨道关键帧排序与去重
        for (Vmd_Bone_Track& track : result.bone_tracks)
            frames_sort_unique(track.keys);
        for (Vmd_Morph_Track& track : result.morph_tracks)
            frames_sort_unique(track.keys);
        //时长
        result.duration = static_cast<float>(max_frame) / 30.0f;

        //整体交出结果
        receiver = std::move(result);
        return true;
    }

    //加载 VMD 文件
    bool Vmd_Loader::load_file(const string& path_text, Vmd_Asset& receiver,
        const Vmd_Load_Options& options)
    {
        //先清空输出
        receiver = Vmd_Asset{};
        //路径为空
        if (path_text.empty())
        {
            logger.warn("Vmd_Loader::VMD 路径为空");
            return false;
        }
        const path file_path = detail::string_to_path(path_text);
        uintmax_t byte_count = 0;
        error_code code;
        //文件不存在 / 不可读
        if (!detail::file_size_get(file_path, byte_count, code))
        {
            logger.warn("Vmd_Loader::无法读取 VMD 文件 ({})", path_text);
            return false;
        }
        //空文件或超限
        if (byte_count == 0 || byte_count > options.file_size_limit)
        {
            logger.warn("Vmd_Loader::VMD 体量非法（{} 字节，上限 {}）", byte_count, options.file_size_limit);
            return false;
        }
        //整文件读取
        vector<unsigned char> bytes;
        if (!detail::file_read_whole(file_path, bytes, code))
        {
            logger.warn("Vmd_Loader::VMD 读取失败 ({})", path_text);
            return false;
        }
        //交由内存解析入口
        return load_memory(bytes.data(), bytes.size(), receiver, options);
    }
}
