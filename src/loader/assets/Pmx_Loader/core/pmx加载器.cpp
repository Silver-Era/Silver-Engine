//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//路径字符串转换（UTF-8 ↔ 文件系统路径）
#include "src/detail/methods/路径字符串转换.h"
//文件路径校验、体量获取与整文件读取
#include "src/detail/methods/文件路径可用性校验.h"
//日志系统
#include "src/log/日志系统运行包.h"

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

            //读取无符号 8 位
            uint8_t u8(void)
            {
                uint8_t value = 0;
                read_bytes(&value, sizeof(value));
                return value;
            }

            //读取无符号 16 位
            uint16_t u16(void)
            {
                uint16_t value = 0;
                read_bytes(&value, sizeof(value));
                return value;
            }

            //读取无符号 32 位
            uint32_t u32(void)
            {
                uint32_t value = 0;
                read_bytes(&value, sizeof(value));
                return value;
            }

            //读取有符号 32 位
            int32_t i32(void)
            {
                int32_t value = 0;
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

        //UTF-16LE 字节转 UTF-8 字符串
        string utf16le_to_utf8(const uint8_t* bytes, size_t byte_count)
        {
            string out;
            const size_t unit_count = byte_count / 2;
            for (size_t index = 0; index < unit_count; ++index)
            {
                //当前 16 位码元
                uint32_t code = static_cast<uint32_t>(bytes[index * 2])
                    | (static_cast<uint32_t>(bytes[index * 2 + 1]) << 8);
                //代理对（高代理 + 低代理合成增补码点）
                if (code >= 0xD800 && code <= 0xDBFF && index + 1 < unit_count)
                {
                    const uint32_t low = static_cast<uint32_t>(bytes[(index + 1) * 2])
                        | (static_cast<uint32_t>(bytes[(index + 1) * 2 + 1]) << 8);
                    if (low >= 0xDC00 && low <= 0xDFFF)
                    {
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        index += 1;
                    }
                }
                //孤立代理按替换字符处理
                if (code >= 0xD800 && code <= 0xDFFF)
                    code = 0xFFFD;
                utf8_append(out, code);
            }
            return out;
        }

        //读取 PMX 文本（int32 字节长度 ＋ 按编码解码）
        string read_text(Reader& reader, uint8_t encoding)
        {
            const int32_t length = reader.i32();
            //长度非法或越界
            if (!reader.ok() || length < 0 || static_cast<size_t>(length) > reader.remaining())
            {
                reader.fail();
                return string();
            }
            //空文本
            if (length == 0)
                return string();
            vector<uint8_t> bytes(static_cast<size_t>(length));
            reader.read_bytes(bytes.data(), bytes.size());
            //UTF-16LE 解码
            if (encoding == 0)
                return utf16le_to_utf8(bytes.data(), bytes.size());
            //UTF-8 原样拷贝
            return string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }

        //路径分隔符统一为正斜杠
        void path_slash_normalize(string& text)
        {
            for (char& ch : text)
            {
                if (ch == '\\')
                    ch = '/';
            }
        }

        //有符号索引读取（1 / 2 / 4 字节）
        bool read_signed_index(Reader& reader, int size, int32_t& out)
        {
            //按索引宽度读取
            if (size == 1)
                out = static_cast<int8_t>(reader.u8());
            else if (size == 2)
                out = static_cast<int16_t>(reader.u16());
            else if (size == 4)
                out = reader.i32();
            else
                return false;
            return reader.ok();
        }

        //无符号索引读取（1 / 2 / 4 字节）
        bool read_unsigned_index(Reader& reader, int size, uint32_t& out)
        {
            //按索引宽度读取
            if (size == 1)
                out = reader.u8();
            else if (size == 2)
                out = reader.u16();
            else if (size == 4)
                out = reader.u32();
            else
                return false;
            return reader.ok();
        }

        //索引宽度合法性判定
        bool index_size_valid(int size)
        {
            return size == 1 || size == 2 || size == 4;
        }

        /*
        位置换算（MMD 左手 Y-up → 引擎右手 Y-up ＋ 单位缩放）
        Z 取反翻转手性，X / Y 保持，再乘单位比例换算为米。
        */
        void position_convert(const float source[3], float scale, float target[3])
        {
            target[0] = source[0] * scale;
            target[1] = source[1] * scale;
            target[2] = -source[2] * scale;
        }

        //法线换算（Z 取反，不做单位缩放）
        void normal_convert(const float source[3], float target[3])
        {
            target[0] = source[0];
            target[1] = source[1];
            target[2] = -source[2];
        }

        //权重归一化（负值钳零；全零时回落首槽 1）
        void weight_normalize(float weights[4])
        {
            for (size_t slot = 0; slot < 4; ++slot)
            {
                if (!std::isfinite(weights[slot]) || weights[slot] < 0.0f)
                    weights[slot] = 0.0f;
            }
            const float sum = weights[0] + weights[1] + weights[2] + weights[3];
            //全零权重回落首槽
            if (sum <= 0.0000001f)
            {
                weights[0] = 1.0f;
                weights[1] = 0.0f;
                weights[2] = 0.0f;
                weights[3] = 0.0f;
                return;
            }
            for (size_t slot = 0; slot < 4; ++slot)
                weights[slot] /= sum;
        }

        //PMX 文本读取失败时的清理（统一日志）
        bool parse_failed(const string& reason)
        {
            logger.warn("Pmx_Loader::解析失败：{}", reason);
            return false;
        }
    }

    //从内存解析 PMX
    bool Pmx_Loader::load_memory(const uint8_t* data, size_t size, Pmx_Asset& receiver,
        const Pmx_Load_Options& options)
    {
        //先清空输出（任何失败路径都保持空）
        receiver = Pmx_Asset{};
        //空指针 / 空数据
        if (data == nullptr || size < 16)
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

        Reader reader(data, size);
        //文件头魔数 "PMX "
        char magic[4] = {};
        reader.read_bytes(magic, sizeof(magic));
        if (!reader.ok() || memcmp(magic, "PMX ", 4) != 0)
            return parse_failed("文件头魔数不是 PMX");

        //版本号（支持 2.0 / 2.1）
        const float version = reader.f32();
        if (!reader.ok() || version < 1.99f || version > 2.11f)
            return parse_failed("PMX 版本不支持");

        //全局参数块
        const uint8_t globals_count = reader.u8();
        if (!reader.ok() || globals_count < 8)
            return parse_failed("全局参数块长度非法");
        uint8_t globals[8] = {};
        reader.read_bytes(globals, sizeof(globals));
        //多余全局参数跳过
        if (globals_count > 8)
            reader.skip(static_cast<size_t>(globals_count - 8));
        if (!reader.ok())
            return parse_failed("全局参数块读取越界");

        const uint8_t encoding = globals[0];
        const uint8_t additional_uv_count = globals[1];
        const int vertex_index_size = globals[2];
        const int texture_index_size = globals[3];
        const int material_index_size = globals[4];
        const int bone_index_size = globals[5];
        const int morph_index_size = globals[6];
        const int rigidbody_index_size = globals[7];
        //编码与索引宽度校验
        if (encoding != 0 && encoding != 1)
            return parse_failed("文本编码非法");
        if (additional_uv_count > 4)
            return parse_failed("附加 UV 数量非法");
        if (!index_size_valid(vertex_index_size) || !index_size_valid(texture_index_size)
            || !index_size_valid(material_index_size) || !index_size_valid(bone_index_size)
            || !index_size_valid(morph_index_size) || !index_size_valid(rigidbody_index_size))
            return parse_failed("索引宽度非法");

        //模型信息
        Pmx_Asset result;
        result.additional_uv_count = additional_uv_count;
        result.name = read_text(reader, encoding);
        result.name_english = read_text(reader, encoding);
        result.comment = read_text(reader, encoding);
        result.comment_english = read_text(reader, encoding);
        if (!reader.ok())
            return parse_failed("模型信息读取越界");

        //顶点
        const int32_t vertex_count = reader.i32();
        if (!reader.ok() || vertex_count <= 0 || vertex_count > 10000000)
            return parse_failed("顶点数量非法");
        if (static_cast<size_t>(vertex_count) > reader.remaining())
            return parse_failed("顶点数据越界");
        result.mesh.vertices.resize(static_cast<size_t>(vertex_count));
        for (int32_t index = 0; index < vertex_count; ++index)
        {
            Pmx_Vertex& vertex = result.mesh.vertices[static_cast<size_t>(index)];
            float raw_position[3] = {};
            float raw_normal[3] = {};
            reader.f32_array(raw_position, 3);
            reader.f32_array(raw_normal, 3);
            reader.f32_array(vertex.uv, 2);
            //附加 UV 跳过（引擎一期只使用 UV0）
            if (additional_uv_count > 0)
                reader.skip(static_cast<size_t>(additional_uv_count) * 16);
            //权重类型
            const uint8_t weight_type = reader.u8();
            if (!reader.ok() || weight_type > 4)
                return parse_failed("顶点权重类型非法");
            vertex.weight_type = static_cast<Pmx_Weight_Type>(weight_type);
            int32_t bones[4] = { -1, -1, -1, -1 };
            float weights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            //按权重类型读取关节与权重
            if (weight_type == 0)
            {
                //BDEF1：单骨骼全权重
                read_signed_index(reader, bone_index_size, bones[0]);
                weights[0] = 1.0f;
            }
            else if (weight_type == 1)
            {
                //BDEF2：双骨骼线性权重
                read_signed_index(reader, bone_index_size, bones[0]);
                read_signed_index(reader, bone_index_size, bones[1]);
                weights[0] = reader.f32();
                weights[1] = 1.0f - weights[0];
            }
            else if (weight_type == 2 || weight_type == 4)
            {
                //BDEF4 / QDEF：四骨骼权重（QDEF 一期按 BDEF4 近似）
                for (size_t slot = 0; slot < 4; ++slot)
                    read_signed_index(reader, bone_index_size, bones[slot]);
                reader.f32_array(weights, 4);
            }
            else
            {
                //SDEF：双骨骼权重 ＋ 球面参数（一期按 BDEF2 近似并跳过 C / R0 / R1）
                read_signed_index(reader, bone_index_size, bones[0]);
                read_signed_index(reader, bone_index_size, bones[1]);
                weights[0] = reader.f32();
                weights[1] = 1.0f - weights[0];
                reader.skip(9 * sizeof(float));
            }
            //边缩放（引擎不使用，读出跳过）
            (void)reader.f32();
            if (!reader.ok())
                return parse_failed("顶点数据读取越界");
            //关节下标范围检查（须在 uint16 内）
            for (size_t slot = 0; slot < 4; ++slot)
            {
                if (weights[slot] <= 0.0f)
                {
                    vertex.joint[slot] = 0;
                    continue;
                }
                if (bones[slot] < 0 || bones[slot] > 65535)
                    return parse_failed("顶点关节下标越界");
                vertex.joint[slot] = static_cast<uint16_t>(bones[slot]);
            }
            weight_normalize(weights);
            for (size_t slot = 0; slot < 4; ++slot)
                vertex.weight[slot] = weights[slot];
            //坐标与法线换算
            position_convert(raw_position, scale, vertex.position);
            normal_convert(raw_normal, vertex.normal);
        }

        //面索引
        const int32_t face_vertex_count = reader.i32();
        if (!reader.ok() || face_vertex_count <= 0 || face_vertex_count % 3 != 0)
            return parse_failed("面索引数量非法");
        if (static_cast<size_t>(face_vertex_count) * static_cast<size_t>(vertex_index_size) > reader.remaining())
            return parse_failed("面索引数据越界");
        result.mesh.indices.resize(static_cast<size_t>(face_vertex_count));
        for (int32_t index = 0; index < face_vertex_count; ++index)
        {
            uint32_t vertex_index = 0;
            if (!read_unsigned_index(reader, vertex_index_size, vertex_index))
                return parse_failed("面索引读取越界");
            //越界索引
            if (vertex_index >= static_cast<uint32_t>(vertex_count))
                return parse_failed("面索引越界");
            result.mesh.indices[static_cast<size_t>(index)] = vertex_index;
        }
        //绕序反转（Z 取反翻转手性后保持正面朝向一致）
        for (size_t triangle = 0; triangle < result.mesh.indices.size(); triangle += 3)
            std::swap(result.mesh.indices[triangle + 1], result.mesh.indices[triangle + 2]);

        //纹理路径表
        const int32_t texture_count = reader.i32();
        if (!reader.ok() || texture_count < 0 || texture_count > 65536)
            return parse_failed("纹理数量非法");
        result.textures.reserve(static_cast<size_t>(texture_count));
        for (int32_t index = 0; index < texture_count; ++index)
        {
            string texture_path = read_text(reader, encoding);
            if (!reader.ok())
                return parse_failed("纹理路径读取越界");
            path_slash_normalize(texture_path);
            result.textures.push_back(std::move(texture_path));
        }

        //材质
        const int32_t material_count = reader.i32();
        if (!reader.ok() || material_count < 0 || material_count > 65536)
            return parse_failed("材质数量非法");
        result.materials.resize(static_cast<size_t>(material_count));
        uint32_t section_cursor = 0;
        for (int32_t index = 0; index < material_count; ++index)
        {
            Pmx_Material& material = result.materials[static_cast<size_t>(index)];
            material.name = read_text(reader, encoding);
            material.name_english = read_text(reader, encoding);
            reader.f32_array(material.diffuse, 4);
            reader.f32_array(material.specular, 3);
            material.specular_sharpness = reader.f32();
            reader.f32_array(material.ambient, 3);
            material.flags = reader.u8();
            reader.f32_array(material.edge_color, 4);
            material.edge_size = reader.f32();
            read_signed_index(reader, texture_index_size, material.texture_index);
            read_signed_index(reader, texture_index_size, material.sphere_texture_index);
            material.sphere_mode = reader.u8();
            material.toon_flag = reader.u8();
            //toon 引用（模型内贴图索引或共享 toon 序号）
            if (material.toon_flag == 0)
                read_signed_index(reader, texture_index_size, material.toon_index);
            else if (material.toon_flag == 1)
                material.toon_index = static_cast<int32_t>(reader.u8());
            else
                return parse_failed("材质 toon 引用类型非法");
            material.memo = read_text(reader, encoding);
            const int32_t material_face_count = reader.i32();
            if (!reader.ok() || material_face_count < 0 || material_face_count % 3 != 0)
                return parse_failed("材质面数非法");
            material.face_vertex_count = static_cast<uint32_t>(material_face_count);
            //贴图索引范围检查
            if (material.texture_index < -1 || material.texture_index >= texture_count)
                return parse_failed("材质贴图索引越界");
            if (material.sphere_texture_index < -1 || material.sphere_texture_index >= texture_count)
                return parse_failed("材质 sphere 贴图索引越界");
            if (material.toon_flag == 0)
            {
                if (material.toon_index < -1 || material.toon_index >= texture_count)
                    return parse_failed("材质 toon 贴图索引越界");
            }
            else if (material.toon_index < 0 || material.toon_index > 9)
                return parse_failed("材质共享 toon 序号越界");
            //材质分段（索引范围不得超出面索引总数）
            if (static_cast<size_t>(material.face_vertex_count) > result.mesh.indices.size() - section_cursor)
                return parse_failed("材质面索引总数超出范围");
            Pmx_Section section;
            section.first_index = section_cursor;
            section.index_count = material.face_vertex_count;
            section.material = index;
            result.mesh.sections.push_back(section);
            section_cursor += material.face_vertex_count;
        }
        //材质未覆盖全部索引时补一个无材质分段
        if (section_cursor < result.mesh.indices.size())
        {
            Pmx_Section tail_section;
            tail_section.first_index = section_cursor;
            tail_section.index_count = static_cast<uint32_t>(result.mesh.indices.size()) - section_cursor;
            tail_section.material = -1;
            result.mesh.sections.push_back(tail_section);
        }

        //骨骼
        const int32_t bone_count = reader.i32();
        if (!reader.ok() || bone_count < 0 || bone_count > 65535)
            return parse_failed("骨骼数量非法");
        result.bones.resize(static_cast<size_t>(bone_count));
        for (int32_t index = 0; index < bone_count; ++index)
        {
            Pmx_Bone& bone = result.bones[static_cast<size_t>(index)];
            bone.name = read_text(reader, encoding);
            bone.name_english = read_text(reader, encoding);
            float raw_position[3] = {};
            reader.f32_array(raw_position, 3);
            position_convert(raw_position, scale, bone.position);
            read_signed_index(reader, bone_index_size, bone.parent);
            bone.layer = reader.i32();
            bone.flags = reader.u16();
            //尾部连接目标（bit0 为真 = 骨骼下标，否则 = 偏移位置）
            if ((bone.flags & 0x0001u) != 0)
            {
                read_signed_index(reader, bone_index_size, bone.tail_bone);
            }
            else
            {
                float raw_tail[3] = {};
                reader.f32_array(raw_tail, 3);
                position_convert(raw_tail, scale, bone.tail_position);
            }
            //附加旋转 / 移动（bit7 局部付与 / bit8 旋转付与 / bit9 移动付与）
            if ((bone.flags & 0x0300u) != 0)
            {
                int32_t append_parent = -1;
                read_signed_index(reader, bone_index_size, append_parent);
                const float ratio = reader.f32();
                //按标志位归类旋转 / 移动父级
                if ((bone.flags & 0x0100u) != 0)
                {
                    bone.append_parent = append_parent;
                    bone.append_ratio = ratio;
                }
                if ((bone.flags & 0x0200u) != 0)
                {
                    bone.append_move_parent = append_parent;
                    bone.append_move_ratio = ratio;
                }
            }
            //固定轴
            if ((bone.flags & 0x0400u) != 0)
                reader.f32_array(bone.axis, 3);
            //局部轴
            if ((bone.flags & 0x0800u) != 0)
            {
                reader.f32_array(bone.local_x, 3);
                reader.f32_array(bone.local_z, 3);
            }
            //外部父变形
            if ((bone.flags & 0x2000u) != 0)
                bone.external_parent = reader.i32();
            //IK 链（一期保留不求值）
            if ((bone.flags & 0x0020u) != 0)
            {
                bone.has_ik = true;
                read_signed_index(reader, bone_index_size, bone.ik_target);
                bone.ik_loop = reader.i32();
                bone.ik_limit = reader.f32();
                const int32_t link_count = reader.i32();
                if (!reader.ok() || link_count < 0 || link_count > 65536)
                    return parse_failed("IK 链数量非法");
                for (int32_t link = 0; link < link_count; ++link)
                {
                    int32_t link_bone = -1;
                    read_signed_index(reader, bone_index_size, link_bone);
                    bone.ik_links.push_back(link_bone);
                    const uint8_t has_limit = reader.u8();
                    if (has_limit != 0)
                        reader.skip(6 * sizeof(float));
                }
            }
            if (!reader.ok())
                return parse_failed("骨骼数据读取越界");
            //父骨骼下标范围检查
            if (bone.parent < -1 || bone.parent >= bone_count)
                return parse_failed("骨骼父下标越界");
        }

        //顶点关节下标范围检查（须指向已存在骨骼）
        for (const Pmx_Vertex& vertex : result.mesh.vertices)
        {
            for (size_t slot = 0; slot < 4; ++slot)
            {
                if (vertex.weight[slot] > 0.0f && vertex.joint[slot] >= static_cast<uint16_t>(bone_count))
                    return parse_failed("顶点关节下标超出骨骼数量");
            }
        }

        //变形
        const int32_t morph_count = reader.i32();
        if (!reader.ok() || morph_count < 0 || morph_count > 65536)
            return parse_failed("变形数量非法");
        uint32_t skipped_morph_count = 0;
        for (int32_t index = 0; index < morph_count; ++index)
        {
            const string morph_name = read_text(reader, encoding);
            const string morph_name_english = read_text(reader, encoding);
            //面板与类型
            (void)reader.u8();
            const uint8_t morph_type = reader.u8();
            const int32_t offset_count = reader.i32();
            if (!reader.ok() || offset_count < 0 || offset_count > 10000000)
                return parse_failed("变形偏移数量非法");
            //顶点 morph 转换
            if (morph_type == 1)
            {
                Pmx_Morph morph;
                morph.name = morph_name;
                morph.name_english = morph_name_english;
                morph.offsets.reserve(static_cast<size_t>(offset_count));
                Morph_Target target;
                target.name = morph_name;
                target.default_weight = 0.0f;
                target.deltas.reserve(static_cast<size_t>(offset_count));
                for (int32_t offset = 0; offset < offset_count; ++offset)
                {
                    uint32_t vertex_index = 0;
                    if (!read_unsigned_index(reader, vertex_index_size, vertex_index))
                        return parse_failed("顶点 morph 索引读取越界");
                    if (vertex_index >= static_cast<uint32_t>(vertex_count))
                        return parse_failed("顶点 morph 索引越界");
                    float raw_offset[3] = {};
                    reader.f32_array(raw_offset, 3);
                    if (!reader.ok())
                        return parse_failed("顶点 morph 偏移读取越界");
                    Pmx_Morph_Offset morph_offset;
                    morph_offset.vertex_index = vertex_index;
                    position_convert(raw_offset, scale, morph_offset.offset);
                    morph.offsets.push_back(morph_offset);
                    //同步写入渲染层形态目标增量（仅位置增量）
                    Morph_Delta delta;
                    delta.vertex_index = vertex_index;
                    delta.position[0] = morph_offset.offset[0];
                    delta.position[1] = morph_offset.offset[1];
                    delta.position[2] = morph_offset.offset[2];
                    target.deltas.push_back(delta);
                }
                result.morphs.push_back(std::move(morph));
                result.morph_targets.push_back(std::move(target));
                continue;
            }
            //其余 morph 类型解析后跳过
            skipped_morph_count += 1;
            for (int32_t offset = 0; offset < offset_count; ++offset)
            {
                if (morph_type == 0 || morph_type == 9)
                {
                    //分组 / 翻转：变形下标 ＋ 影响率
                    int32_t target_morph = -1;
                    read_signed_index(reader, morph_index_size, target_morph);
                    (void)reader.f32();
                }
                else if (morph_type == 2)
                {
                    //骨骼：骨骼下标 ＋ 平移 3 ＋ 旋转 4
                    int32_t target_bone = -1;
                    read_signed_index(reader, bone_index_size, target_bone);
                    reader.skip(7 * sizeof(float));
                }
                else if (morph_type >= 3 && morph_type <= 7)
                {
                    //UV / 附加 UV：顶点下标 ＋ 偏移 4
                    uint32_t vertex_index = 0;
                    read_unsigned_index(reader, vertex_index_size, vertex_index);
                    reader.skip(4 * sizeof(float));
                }
                else if (morph_type == 8)
                {
                    //材质：材质下标 ＋ 操作 ＋ 28 个浮点字段
                    int32_t target_material = -1;
                    read_signed_index(reader, material_index_size, target_material);
                    (void)reader.u8();
                    reader.skip(28 * sizeof(float));
                }
                else if (morph_type == 10)
                {
                    //冲量：刚体下标 ＋ 局部标志 ＋ 速度 3 ＋ 扭矩 3
                    int32_t target_rigidbody = -1;
                    read_signed_index(reader, rigidbody_index_size, target_rigidbody);
                    (void)reader.u8();
                    reader.skip(6 * sizeof(float));
                }
                else
                {
                    return parse_failed("变形类型非法");
                }
                if (!reader.ok())
                    return parse_failed("变形数据读取越界");
            }
        }
        if (skipped_morph_count > 0)
            logger.warn("Pmx_Loader::已跳过 {} 个非顶点变形（UV / 骨骼 / 材质 / 分组等）", skipped_morph_count);

        //显示枠（解析跳过）
        const int32_t display_frame_count = reader.i32();
        if (!reader.ok() || display_frame_count < 0 || display_frame_count > 65536)
            return parse_failed("显示枠数量非法");
        for (int32_t index = 0; index < display_frame_count; ++index)
        {
            (void)read_text(reader, encoding);
            (void)read_text(reader, encoding);
            (void)reader.u8();
            const int32_t element_count = reader.i32();
            if (!reader.ok() || element_count < 0 || element_count > 1000000)
                return parse_failed("显示枠元素数量非法");
            for (int32_t element = 0; element < element_count; ++element)
            {
                const uint8_t element_type = reader.u8();
                if (element_type == 0)
                {
                    int32_t bone_index = -1;
                    read_signed_index(reader, bone_index_size, bone_index);
                }
                else if (element_type == 1)
                {
                    int32_t morph_index = -1;
                    read_signed_index(reader, morph_index_size, morph_index);
                }
                else
                {
                    return parse_failed("显示枠元素类型非法");
                }
            }
            if (!reader.ok())
                return parse_failed("显示枠读取越界");
        }

        //刚体（解析跳过）
        const int32_t rigidbody_count = reader.i32();
        if (!reader.ok() || rigidbody_count < 0 || rigidbody_count > 65536)
            return parse_failed("刚体数量非法");
        for (int32_t index = 0; index < rigidbody_count; ++index)
        {
            (void)read_text(reader, encoding);
            (void)read_text(reader, encoding);
            int32_t bone_index = -1;
            read_signed_index(reader, bone_index_size, bone_index);
            (void)reader.u8();
            (void)reader.u16();
            (void)reader.u8();
            //尺寸 3 ＋ 位置 3 ＋ 旋转 3 ＋ 质量 / 阻尼 / 反发 / 摩擦 5
            reader.skip(14 * sizeof(float));
            (void)reader.u8();
            if (!reader.ok())
                return parse_failed("刚体读取越界");
        }

        //关节（解析跳过）
        const int32_t joint_count = reader.i32();
        if (!reader.ok() || joint_count < 0 || joint_count > 65536)
            return parse_failed("关节数量非法");
        for (int32_t index = 0; index < joint_count; ++index)
        {
            (void)read_text(reader, encoding);
            (void)read_text(reader, encoding);
            (void)reader.u8();
            int32_t rigidbody_a = -1;
            int32_t rigidbody_b = -1;
            read_signed_index(reader, rigidbody_index_size, rigidbody_a);
            read_signed_index(reader, rigidbody_index_size, rigidbody_b);
            //位置 3 ＋ 旋转 3 ＋ 限制 4×3 ＋ 弹簧 2×3
            reader.skip(24 * sizeof(float));
            if (!reader.ok())
                return parse_failed("关节读取越界");
        }

        //2.1 软体段（全部运行时数据已解析，直接忽略后续字节）
        if (version >= 2.1f)
        {
            (void)reader.i32();
            if (!reader.ok())
                return parse_failed("软体段读取越界");
        }

        //空网格校验
        if (result.mesh.vertices.empty() || result.mesh.indices.empty())
            return parse_failed("网格为空");

        //整体交出结果
        receiver = std::move(result);
        return true;
    }

    //加载 PMX 文件
    bool Pmx_Loader::load_file(const string& path_text, Pmx_Asset& receiver,
        const Pmx_Load_Options& options)
    {
        //先清空输出
        receiver = Pmx_Asset{};
        //路径为空
        if (path_text.empty())
        {
            logger.warn("Pmx_Loader::PMX 路径为空");
            return false;
        }
        const path file_path = detail::string_to_path(path_text);
        uintmax_t byte_count = 0;
        error_code code;
        //文件不存在 / 不可读
        if (!detail::file_size_get(file_path, byte_count, code))
        {
            logger.warn("Pmx_Loader::无法读取 PMX 文件 ({})", path_text);
            return false;
        }
        //空文件或超限
        if (byte_count == 0 || byte_count > options.file_size_limit)
        {
            logger.warn("Pmx_Loader::PMX 体量非法（{} 字节，上限 {}）", byte_count, options.file_size_limit);
            return false;
        }
        //整文件读取
        vector<unsigned char> bytes;
        if (!detail::file_read_whole(file_path, bytes, code))
        {
            logger.warn("Pmx_Loader::PMX 读取失败 ({})", path_text);
            return false;
        }
        //交由内存解析入口
        return load_memory(bytes.data(), bytes.size(), receiver, options);
    }
}
