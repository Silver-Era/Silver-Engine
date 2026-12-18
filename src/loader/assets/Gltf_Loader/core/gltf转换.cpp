//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//解析限制
#include "gltf配置.h"
//模型转换声明
#include "gltf转换.h"
//日志系统
#include "src/log/日志系统运行包.h"
//Draco 解码器（仅本实现单元使用，不进入对外头）
#include "draco/compression/decode.h"
#include "draco/mesh/mesh.h"

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //图元转换结果
        enum class Primitive_Result
        {
            //转换成功
            ok,
            //不支持的图元（跳过）
            skip,
            //数据非法（整份失败）
            fail
        };

        //组件类型字节数（不支持的组件返回 0）
        size_t component_bytes(int component_type)
        {
            switch (component_type)
            {
            case TINYGLTF_COMPONENT_TYPE_BYTE:
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                return 1u;
            case TINYGLTF_COMPONENT_TYPE_SHORT:
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                return 2u;
            case TINYGLTF_COMPONENT_TYPE_INT:
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
            case TINYGLTF_COMPONENT_TYPE_FLOAT:
                return 4u;
            default:
                return 0u;
            }
        }

        //访问器类型对应的分量数（不支持的类型返回 0）
        int type_components(int accessor_type)
        {
            switch (accessor_type)
            {
            case TINYGLTF_TYPE_SCALAR:
                return 1;
            case TINYGLTF_TYPE_VEC2:
                return 2;
            case TINYGLTF_TYPE_VEC3:
                return 3;
            case TINYGLTF_TYPE_VEC4:
                return 4;
            default:
                return 0;
            }
        }

        /*
        访问器位置解析
        把 bufferView 起点、访问器偏移、元素步长与缓冲区体量都校验一遍；
        任一项越界即失败，避免后续按错误偏移读取内存。
        */
        bool accessor_range_get(const tinygltf::Model& model, const tinygltf::Accessor& accessor,
            int expected_components, size_t& start_out, size_t& stride_out,
            size_t& element_size_out, const unsigned char*& buffer_out, string& error)
        {
            //访问器未挂 bufferView（稀疏访问器）
            if (accessor.bufferView < 0
                || static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size())
            {
                error = "访问器缺少有效 bufferView（稀疏访问器不支持）";
                return false;
            }
            const tinygltf::BufferView& buffer_view = model.bufferViews[accessor.bufferView];
            //bufferView 指向的缓冲区非法
            if (buffer_view.buffer < 0
                || static_cast<size_t>(buffer_view.buffer) >= model.buffers.size())
            {
                error = "bufferView 指向的缓冲区非法";
                return false;
            }
            //分量数与期望不符
            const int components = type_components(accessor.type);
            if (components != expected_components)
            {
                error = "访问器分量数与期望不符";
                return false;
            }
            //组件类型不支持
            const size_t component_size = component_bytes(accessor.componentType);
            if (component_size == 0)
            {
                error = "访问器组件类型不支持";
                return false;
            }
            const size_t element_size = component_size * static_cast<size_t>(components);
            //步长为 0 表示紧排
            const size_t stride = buffer_view.byteStride == 0
                ? element_size : buffer_view.byteStride;
            const size_t start = buffer_view.byteOffset + accessor.byteOffset;
            const size_t buffer_size = model.buffers[buffer_view.buffer].data.size();
            //末元素越界
            const size_t last_end = start
                + stride * static_cast<size_t>(accessor.count == 0 ? 0 : accessor.count - 1)
                + element_size;
            if (start > buffer_size || last_end > buffer_size)
            {
                error = "访问器数据越界";
                return false;
            }
            start_out = start;
            stride_out = stride;
            element_size_out = element_size;
            buffer_out = model.buffers[buffer_view.buffer].data.data();
            return true;
        }

        //单个分量读取（整数分量按 normalized 归一化）
        bool component_read(const unsigned char* pointer, int component_type, bool normalized,
            float& value_out)
        {
            switch (component_type)
            {
            case TINYGLTF_COMPONENT_TYPE_FLOAT:
            {
                float value = 0.0f;
                memcpy(&value, pointer, sizeof(float));
                value_out = value;
                return true;
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            {
                uint8_t value = 0;
                memcpy(&value, pointer, sizeof(uint8_t));
                value_out = normalized ? static_cast<float>(value) / 255.0f
                    : static_cast<float>(value);
                return true;
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
            {
                uint16_t value = 0;
                memcpy(&value, pointer, sizeof(uint16_t));
                value_out = normalized ? static_cast<float>(value) / 65535.0f
                    : static_cast<float>(value);
                return true;
            }
            case TINYGLTF_COMPONENT_TYPE_BYTE:
            {
                int8_t value = 0;
                memcpy(&value, pointer, sizeof(int8_t));
                //归一化时负数下限钳到 −1（−128 / 127 会略小于 −1）
                value_out = normalized
                    ? (std::max)(-1.0f, static_cast<float>(value) / 127.0f)
                    : static_cast<float>(value);
                return true;
            }
            case TINYGLTF_COMPONENT_TYPE_SHORT:
            {
                int16_t value = 0;
                memcpy(&value, pointer, sizeof(int16_t));
                //归一化时负数下限钳到 −1（−32768 / 32767 会略小于 −1）
                value_out = normalized
                    ? (std::max)(-1.0f, static_cast<float>(value) / 32767.0f)
                    : static_cast<float>(value);
                return true;
            }
            default:
                return false;
            }
        }

        //浮点访问器读取（顶点属性）
        bool accessor_float_read(const tinygltf::Model& model, int accessor_index,
            int expected_components, vector<float>& out, string& error)
        {
            //下标非法
            if (accessor_index < 0
                || static_cast<size_t>(accessor_index) >= model.accessors.size())
            {
                error = "访问器下标非法";
                return false;
            }
            const tinygltf::Accessor& accessor = model.accessors[accessor_index];
            //顶点数量超限
            if (accessor.count > gltf_detail::max_attributes)
            {
                error = "访问器元素数量超限";
                return false;
            }
            size_t start = 0;
            size_t stride = 0;
            size_t element_size = 0;
            const unsigned char* buffer = nullptr;
            if (!accessor_range_get(model, accessor, expected_components, start, stride,
                element_size, buffer, error))
                return false;

            const size_t component_size = element_size / static_cast<size_t>(expected_components);
            out.resize(static_cast<size_t>(accessor.count) * static_cast<size_t>(expected_components));
            for (size_t element = 0; element < static_cast<size_t>(accessor.count); ++element)
            {
                const unsigned char* base = buffer + start + stride * element;
                for (int component = 0; component < expected_components; ++component)
                {
                    float value = 0.0f;
                    if (!component_read(base + component_size * static_cast<size_t>(component),
                        accessor.componentType, accessor.normalized, value))
                    {
                        error = "访问器组件读取失败";
                        return false;
                    }
                    out[element * static_cast<size_t>(expected_components)
                        + static_cast<size_t>(component)] = value;
                }
            }
            return true;
        }

        //无符号整数访问器读取（索引）
        bool accessor_index_read(const tinygltf::Model& model, int accessor_index,
            vector<uint32_t>& out, string& error)
        {
            //下标非法
            if (accessor_index < 0
                || static_cast<size_t>(accessor_index) >= model.accessors.size())
            {
                error = "索引访问器下标非法";
                return false;
            }
            const tinygltf::Accessor& accessor = model.accessors[accessor_index];
            //索引数量超限
            if (accessor.count > gltf_detail::max_indices)
            {
                error = "索引数量超限";
                return false;
            }
            //只接受标量
            if (accessor.type != TINYGLTF_TYPE_SCALAR)
            {
                error = "索引访问器必须为标量";
                return false;
            }
            size_t start = 0;
            size_t stride = 0;
            size_t element_size = 0;
            const unsigned char* buffer = nullptr;
            if (!accessor_range_get(model, accessor, 1, start, stride, element_size,
                buffer, error))
                return false;

            out.resize(static_cast<size_t>(accessor.count));
            for (size_t element = 0; element < out.size(); ++element)
            {
                const unsigned char* pointer = buffer + start + stride * element;
                switch (accessor.componentType)
                {
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                {
                    uint8_t value = 0;
                    memcpy(&value, pointer, sizeof(uint8_t));
                    out[element] = value;
                    break;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                {
                    uint16_t value = 0;
                    memcpy(&value, pointer, sizeof(uint16_t));
                    out[element] = value;
                    break;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                {
                    uint32_t value = 0;
                    memcpy(&value, pointer, sizeof(uint32_t));
                    out[element] = value;
                    break;
                }
                default:
                    error = "索引组件类型不支持";
                    return false;
                }
            }
            return true;
        }

        //三维向量叉积（a × b）
        array<float, 3> vector_cross(const array<float, 3>& a, const array<float, 3>& b)
        {
            return {
                a[1] * b[2] - a[2] * b[1],
                a[2] * b[0] - a[0] * b[2],
                a[0] * b[1] - a[1] * b[0],
            };
        }

        /*
        补全缺失法线（按三角形面积加权）
        与 Mesh_Loader 同口径：叉积模长即两倍面积，累加后归一；
        退化面（零长度）回落 +Z，保证着色器不会拿到零法线。
        */
        void normals_fill(Mesh_Data& data)
        {
            //是否存在缺法线顶点
            bool missing = false;
            for (const Vertex& vertex : data.vertices)
            {
                if (vertex.normal[0] == 0.0f && vertex.normal[1] == 0.0f
                    && vertex.normal[2] == 0.0f)
                {
                    missing = true;
                    break;
                }
            }
            //全部已有法线：不做事
            if (!missing)
                return;
            //逐顶点累加法线（初始为零）
            vector<array<float, 3>> accumulated(data.vertices.size());
            for (size_t index = 0; index + 2 < data.indices.size(); index += 3)
            {
                const Vertex& a = data.vertices[data.indices[index]];
                const Vertex& b = data.vertices[data.indices[index + 1]];
                const Vertex& c = data.vertices[data.indices[index + 2]];
                const array<float, 3> edge1 = { b.position[0] - a.position[0],
                    b.position[1] - a.position[1], b.position[2] - a.position[2] };
                const array<float, 3> edge2 = { c.position[0] - a.position[0],
                    c.position[1] - a.position[1], c.position[2] - a.position[2] };
                const array<float, 3> face = vector_cross(edge1, edge2);
                //三个顶点各累加一次
                for (size_t corner = 0; corner < 3; ++corner)
                {
                    array<float, 3>& target = accumulated[data.indices[index + corner]];
                    target[0] += face[0];
                    target[1] += face[1];
                    target[2] += face[2];
                }
            }
            //写回缺法线的顶点
            for (size_t index = 0; index < data.vertices.size(); ++index)
            {
                Vertex& vertex = data.vertices[index];
                //已有法线：保持
                if (vertex.normal[0] != 0.0f || vertex.normal[1] != 0.0f
                    || vertex.normal[2] != 0.0f)
                    continue;
                const array<float, 3>& sum = accumulated[index];
                const float length = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1]
                    + sum[2] * sum[2]);
                //退化（零长度）：回落 +Z
                if (length <= 1.0e-6f)
                {
                    vertex.normal[0] = 0.0f;
                    vertex.normal[1] = 0.0f;
                    vertex.normal[2] = 1.0f;
                    continue;
                }
                vertex.normal[0] = sum[0] / length;
                vertex.normal[1] = sum[1] / length;
                vertex.normal[2] = sum[2] / length;
            }
        }

        /*
        节点局部变换合成
        matrix 存在时原样拷贝（列主序）；否则按 T * R * S 合成：
        旋转先按四元数展开，再按列乘缩放，最后写入平移。
        */
        void node_matrix_build(const tinygltf::Node& node, float (&matrix)[16])
        {
            //平移
            double translation[3] = { 0.0, 0.0, 0.0 };
            if (node.translation.size() == 3)
                for (size_t index = 0; index < 3; ++index)
                    translation[index] = node.translation[index];
            //旋转（四元数 x / y / z / w）
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            double w = 1.0;
            if (node.rotation.size() == 4)
            {
                x = node.rotation[0];
                y = node.rotation[1];
                z = node.rotation[2];
                w = node.rotation[3];
            }
            //缩放
            double scale[3] = { 1.0, 1.0, 1.0 };
            if (node.scale.size() == 3)
                for (size_t index = 0; index < 3; ++index)
                    scale[index] = node.scale[index];

            //显式矩阵优先
            if (node.matrix.size() == 16)
            {
                for (size_t index = 0; index < 16; ++index)
                    matrix[index] = static_cast<float>(node.matrix[index]);
                return;
            }

            //四元数展开为行主序旋转矩阵
            const double xx = x * x;
            const double yy = y * y;
            const double zz = z * z;
            const double xy = x * y;
            const double xz = x * z;
            const double yz = y * z;
            const double xw = x * w;
            const double yw = y * w;
            const double zw = z * w;
            const double r0 = 1.0 - 2.0 * (yy + zz);
            const double r1 = 2.0 * (xy - zw);
            const double r2 = 2.0 * (xz + yw);
            const double r3 = 2.0 * (xy + zw);
            const double r4 = 1.0 - 2.0 * (xx + zz);
            const double r5 = 2.0 * (yz - xw);
            const double r6 = 2.0 * (xz - yw);
            const double r7 = 2.0 * (yz + xw);
            const double r8 = 1.0 - 2.0 * (xx + yy);

            //列主序写入：旋转列乘缩放，末列写平移
            matrix[0] = static_cast<float>(r0 * scale[0]);
            matrix[1] = static_cast<float>(r3 * scale[0]);
            matrix[2] = static_cast<float>(r6 * scale[0]);
            matrix[3] = 0.0f;
            matrix[4] = static_cast<float>(r1 * scale[1]);
            matrix[5] = static_cast<float>(r4 * scale[1]);
            matrix[6] = static_cast<float>(r7 * scale[1]);
            matrix[7] = 0.0f;
            matrix[8] = static_cast<float>(r2 * scale[2]);
            matrix[9] = static_cast<float>(r5 * scale[2]);
            matrix[10] = static_cast<float>(r8 * scale[2]);
            matrix[11] = 0.0f;
            matrix[12] = static_cast<float>(translation[0]);
            matrix[13] = static_cast<float>(translation[1]);
            matrix[14] = static_cast<float>(translation[2]);
            matrix[15] = 1.0f;
        }

        //Draco 压缩扩展名
        const char* const draco_extension_name = "KHR_draco_mesh_compression";

        //Draco 顶点去重键（各属性映射值下标）
        struct Draco_Vertex_Key
        {
            //位置属性值下标
            uint32_t position = 0;
            //法线属性值下标
            uint32_t normal = 0;
            //纹理坐标属性值下标
            uint32_t uv = 0;

            //相等比较
            bool operator==(const Draco_Vertex_Key& other) const
            {
                return position == other.position && normal == other.normal && uv == other.uv;
            }
        };

        //Draco 顶点去重键哈希
        struct Draco_Vertex_Key_Hash
        {
            //哈希计算（FNV 变体混合三下标）
            size_t operator()(const Draco_Vertex_Key& key) const
            {
                uint64_t value = key.position;
                value = value * 1099511628211ull ^ key.normal;
                value = value * 1099511628211ull ^ key.uv;
                return static_cast<size_t>(value);
            }
        };

        //取图元的 Draco 压缩扩展（不存在返回空）
        const tinygltf::Value* draco_extension_get(const tinygltf::Primitive& primitive)
        {
            auto found = primitive.extensions.find(draco_extension_name);
            if (found == primitive.extensions.end())
                return nullptr;
            return &found->second;
        }

        //取 Draco 扩展属性映射中的唯一属性 id（未提供返回 -1）
        int draco_attribute_id_get(const tinygltf::Value& extension, const char* semantic)
        {
            if (!extension.IsObject() || !extension.Has("attributes"))
                return -1;
            const tinygltf::Value& attributes = extension.Get("attributes");
            if (!attributes.IsObject() || !attributes.Has(semantic))
                return -1;
            const tinygltf::Value& value = attributes.Get(semantic);
            if (!value.IsInt())
                return -1;
            return value.Get<int>();
        }

        //取 Draco 压缩数据切片
        bool draco_buffer_view_get(const tinygltf::Model& model, int view_index,
            const unsigned char*& data_out, size_t& size_out, string& error)
        {
            //bufferView 下标非法
            if (view_index < 0 || static_cast<size_t>(view_index) >= model.bufferViews.size())
            {
                error = "Draco bufferView 下标非法";
                return false;
            }
            const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(view_index)];
            //bufferView 指向的缓冲区非法
            if (view.buffer < 0 || static_cast<size_t>(view.buffer) >= model.buffers.size())
            {
                error = "Draco bufferView 缓冲区非法";
                return false;
            }
            const vector<unsigned char>& buffer = model.buffers[static_cast<size_t>(view.buffer)].data;
            //压缩数据越界或为空
            if (view.byteOffset > buffer.size() || view.byteLength > buffer.size() - view.byteOffset)
            {
                error = "Draco 压缩数据越界";
                return false;
            }
            if (view.byteLength == 0)
            {
                error = "Draco 压缩数据为空";
                return false;
            }
            data_out = buffer.data() + view.byteOffset;
            size_out = static_cast<size_t>(view.byteLength);
            return true;
        }

        //读取 Draco 属性值（按属性映射值下标转 float）
        bool draco_attribute_value_read(const draco::PointAttribute* attribute, uint32_t value_index,
            int components, float* out)
        {
            //属性为空或分量不足
            if (attribute == nullptr || attribute->num_components() < components)
                return false;
            //属性值下标越界
            if (static_cast<size_t>(value_index) >= attribute->size())
                return false;
            return attribute->ConvertValue<float>(draco::AttributeValueIndex(value_index),
                static_cast<int8_t>(components), out);
        }

        /*
        Draco 压缩图元转换（KHR_draco_mesh_compression）
        解码为三角网格后按 POSITION / NORMAL / TEXCOORD_0 属性映射值下标去重生成引擎顶点；
        仅 POSITION 时缺法线由 normals_fill 补齐、缺 UV 填 0；失败整份拒绝。
        */
        Primitive_Result draco_primitive_convert(const tinygltf::Model& model,
            const tinygltf::Primitive& primitive, Gltf_Primitive& out, string& error)
        {
            const tinygltf::Value* extension = draco_extension_get(primitive);
            //扩展结构非法或缺少 bufferView
            if (extension == nullptr || !extension->IsObject() || !extension->Has("bufferView")
                || !extension->Get("bufferView").IsInt())
            {
                error = "Draco 扩展缺少 bufferView";
                return Primitive_Result::fail;
            }
            //属性映射
            const int position_id = draco_attribute_id_get(*extension, "POSITION");
            const int normal_id = draco_attribute_id_get(*extension, "NORMAL");
            const int texcoord_id = draco_attribute_id_get(*extension, "TEXCOORD_0");
            if (position_id < 0)
            {
                error = "Draco 扩展缺少 POSITION 属性";
                return Primitive_Result::fail;
            }
            //压缩数据切片
            const unsigned char* compressed = nullptr;
            size_t compressed_size = 0;
            const int view_index = extension->Get("bufferView").Get<int>();
            if (!draco_buffer_view_get(model, view_index, compressed, compressed_size, error))
                return Primitive_Result::fail;

            //Draco 解码（仅接受三角网格）
            draco::DecoderBuffer buffer;
            buffer.Init(reinterpret_cast<const char*>(compressed), compressed_size);
            draco::Decoder decoder;
            auto geometry_type = draco::Decoder::GetEncodedGeometryType(&buffer);
            if (!geometry_type.ok())
            {
                error = std::format("Draco 几何类型识别失败（{}）", geometry_type.status().error_msg());
                return Primitive_Result::fail;
            }
            if (geometry_type.value() != draco::TRIANGULAR_MESH)
            {
                error = "Draco 数据不是三角网格";
                return Primitive_Result::fail;
            }
            auto decoded = decoder.DecodeMeshFromBuffer(&buffer);
            if (!decoded.ok() || decoded.value() == nullptr)
            {
                error = std::format("Draco 网格解码失败（{}）", decoded.status().error_msg());
                return Primitive_Result::fail;
            }
            std::unique_ptr<draco::Mesh> mesh = std::move(decoded).value();
            if (mesh->num_points() == 0 || mesh->num_faces() == 0)
            {
                error = "Draco 解码结果为空";
                return Primitive_Result::fail;
            }

            //属性指针（位置必需，法线与 UV 可缺）
            const draco::PointAttribute* position_attribute =
                mesh->GetAttributeByUniqueId(static_cast<uint32_t>(position_id));
            if (position_attribute == nullptr || position_attribute->num_components() < 3)
            {
                error = "Draco POSITION 属性无效";
                return Primitive_Result::fail;
            }
            const draco::PointAttribute* normal_attribute = normal_id >= 0
                ? mesh->GetAttributeByUniqueId(static_cast<uint32_t>(normal_id)) : nullptr;
            if (normal_attribute != nullptr && normal_attribute->num_components() < 3)
                normal_attribute = nullptr;
            const draco::PointAttribute* texcoord_attribute = texcoord_id >= 0
                ? mesh->GetAttributeByUniqueId(static_cast<uint32_t>(texcoord_id)) : nullptr;
            if (texcoord_attribute != nullptr && texcoord_attribute->num_components() < 2)
                texcoord_attribute = nullptr;

            //索引数量上限
            const size_t face_count = static_cast<size_t>(mesh->num_faces());
            if (face_count * 3u > gltf_detail::max_indices)
            {
                error = "Draco 图元索引数量超限";
                return Primitive_Result::fail;
            }

            //逐面装配并去重
            Mesh_Data data;
            data.indices.reserve(face_count * 3u);
            std::unordered_map<Draco_Vertex_Key, uint32_t, Draco_Vertex_Key_Hash> vertex_map;
            vertex_map.reserve(static_cast<size_t>(mesh->num_points()));
            for (size_t face_index = 0; face_index < face_count; ++face_index)
            {
                const draco::Mesh::Face& face =
                    mesh->face(draco::FaceIndex(static_cast<uint32_t>(face_index)));
                for (size_t corner = 0; corner < 3; ++corner)
                {
                    const draco::PointIndex point_index = face[corner];
                    Draco_Vertex_Key key;
                    key.position = position_attribute->mapped_index(point_index).value();
                    if (normal_attribute != nullptr)
                        key.normal = normal_attribute->mapped_index(point_index).value();
                    if (texcoord_attribute != nullptr)
                        key.uv = texcoord_attribute->mapped_index(point_index).value();
                    auto found = vertex_map.find(key);
                    uint32_t vertex_index = 0;
                    //已有同属性组合：复用顶点
                    if (found != vertex_map.end())
                        vertex_index = found->second;
                    else
                    {
                        //顶点数量超限
                        if (data.vertices.size() >= gltf_detail::max_attributes)
                        {
                            error = "Draco 图元顶点数量超限";
                            return Primitive_Result::fail;
                        }
                        vertex_index = static_cast<uint32_t>(data.vertices.size());
                        Vertex vertex{};
                        if (!draco_attribute_value_read(position_attribute, key.position, 3, vertex.position))
                        {
                            error = "Draco POSITION 读取失败";
                            return Primitive_Result::fail;
                        }
                        if (normal_attribute != nullptr
                            && !draco_attribute_value_read(normal_attribute, key.normal, 3, vertex.normal))
                        {
                            error = "Draco NORMAL 读取失败";
                            return Primitive_Result::fail;
                        }
                        if (texcoord_attribute != nullptr
                            && !draco_attribute_value_read(texcoord_attribute, key.uv, 2, vertex.uv))
                        {
                            error = "Draco TEXCOORD_0 读取失败";
                            return Primitive_Result::fail;
                        }
                        data.vertices.push_back(vertex);
                        vertex_map.emplace(key, vertex_index);
                    }
                    data.indices.push_back(vertex_index);
                }
            }
            //空数据或索引非法
            if (data.vertices.empty() || data.indices.empty() || data.indices.size() % 3u != 0)
            {
                error = "Draco 图元数据为空或索引非法";
                return Primitive_Result::fail;
            }
            //补全缺失法线
            normals_fill(data);
            out.data = std::move(data);
            out.material = primitive.material;
            return Primitive_Result::ok;
        }

        //单个图元转换（三角面）
        Primitive_Result primitive_convert(const tinygltf::Model& model,
            const tinygltf::Primitive& primitive, Gltf_Primitive& out, string& error)
        {
            //仅支持三角面
            if (primitive.mode != TINYGLTF_MODE_TRIANGLES)
            {
                logger.warn("Gltf_Loader::跳过非三角面图元（mode={}）", primitive.mode);
                return Primitive_Result::skip;
            }
            //Draco 压缩图元走专用解码
            if (draco_extension_get(primitive) != nullptr)
                return draco_primitive_convert(model, primitive, out, error);
            //缺少位置属性
            auto position_found = primitive.attributes.find("POSITION");
            if (position_found == primitive.attributes.end())
            {
                logger.warn("Gltf_Loader::跳过缺少 POSITION 的图元");
                return Primitive_Result::skip;
            }

            //位置
            vector<float> positions;
            if (!accessor_float_read(model, position_found->second, 3, positions, error))
                return Primitive_Result::fail;
            const size_t vertex_count = positions.size() / 3u;
            //空图元
            if (vertex_count == 0)
            {
                logger.warn("Gltf_Loader::跳过顶点数为零的图元");
                return Primitive_Result::skip;
            }
            //顶点数量超限
            if (vertex_count > gltf_detail::max_attributes)
            {
                error = "图元顶点数量超限";
                return Primitive_Result::fail;
            }

            //纹理坐标（可缺）
            vector<float> texcoords;
            auto texcoord_found = primitive.attributes.find("TEXCOORD_0");
            if (texcoord_found != primitive.attributes.end())
            {
                if (!accessor_float_read(model, texcoord_found->second, 2, texcoords, error))
                    return Primitive_Result::fail;
                //分量数与顶点数不符
                if (texcoords.size() / 2u != vertex_count)
                {
                    error = "纹理坐标数量与顶点数不符";
                    return Primitive_Result::fail;
                }
            }

            //法线（可缺，缺时统一补齐）
            vector<float> normals;
            auto normal_found = primitive.attributes.find("NORMAL");
            if (normal_found != primitive.attributes.end())
            {
                if (!accessor_float_read(model, normal_found->second, 3, normals, error))
                    return Primitive_Result::fail;
                //分量数与顶点数不符
                if (normals.size() / 3u != vertex_count)
                {
                    error = "法线数量与顶点数不符";
                    return Primitive_Result::fail;
                }
            }

            //索引（缺省时自动生成）
            vector<uint32_t> indices;
            if (primitive.indices >= 0)
            {
                if (!accessor_index_read(model, primitive.indices, indices, error))
                    return Primitive_Result::fail;
            }
            else
            {
                indices.resize(vertex_count);
                for (size_t index = 0; index < vertex_count; ++index)
                    indices[index] = static_cast<uint32_t>(index);
            }
            //索引数量超限或不是完整三角形
            if (indices.size() > gltf_detail::max_indices)
            {
                error = "图元索引数量超限";
                return Primitive_Result::fail;
            }
            if (indices.size() % 3u != 0)
            {
                error = "图元索引数不是三的倍数";
                return Primitive_Result::fail;
            }

            //逐顶点装配
            Mesh_Data data;
            data.vertices.resize(vertex_count);
            for (size_t index = 0; index < vertex_count; ++index)
                {
                Vertex& vertex = data.vertices[index];
                vertex.position[0] = positions[index * 3u];
                vertex.position[1] = positions[index * 3u + 1u];
                vertex.position[2] = positions[index * 3u + 2u];
                //纹理坐标缺省为 (0,0)
                if (!texcoords.empty())
                {
                    vertex.uv[0] = texcoords[index * 2u];
                    vertex.uv[1] = texcoords[index * 2u + 1u];
                }
                //法线缺省为零向量（后续统一补齐）
                if (!normals.empty())
                {
                    vertex.normal[0] = normals[index * 3u];
                    vertex.normal[1] = normals[index * 3u + 1u];
                    vertex.normal[2] = normals[index * 3u + 2u];
                }
            }

            //索引越界
            for (const uint32_t index : indices)
            {
                if (index >= vertex_count)
                {
                    error = "图元索引越界";
                    return Primitive_Result::fail;
                }
            }
            data.indices = std::move(indices);

            //补全缺失法线
            normals_fill(data);

            //蒙皮属性（JOINTS_0 / WEIGHTS_0；2026-12-18）
            auto joints_found = primitive.attributes.find("JOINTS_0");
            auto weights_found = primitive.attributes.find("WEIGHTS_0");
            if (joints_found != primitive.attributes.end() && weights_found != primitive.attributes.end())
            {
                vector<float> joint_values;
                vector<float> weight_values;
                if (!accessor_float_read(model, joints_found->second, 4, joint_values, error)
                    || !accessor_float_read(model, weights_found->second, 4, weight_values, error))
                    return Primitive_Result::fail;
                if (joint_values.size() != vertex_count * 4u || weight_values.size() != vertex_count * 4u)
                {
                    error = "蒙皮属性数量与顶点数不符";
                    return Primitive_Result::fail;
                }
                out.skin_joints.resize(vertex_count * 4u);
                out.skin_weights = weight_values;
                for (size_t index = 0; index < joint_values.size(); ++index)
                {
                    if (!std::isfinite(joint_values[index]) || joint_values[index] < 0.0f)
                    {
                        error = "蒙皮关节下标非法";
                        return Primitive_Result::fail;
                    }
                    out.skin_joints[index] = static_cast<uint32_t>(joint_values[index] + 0.5f);
                }
            }
            //形态目标（primitive.targets；2026-12-18）
            for (size_t target_index = 0; target_index < primitive.targets.size(); ++target_index)
            {
                const auto& target_map = primitive.targets[target_index];
                auto target_position = target_map.find("POSITION");
                if (target_position == target_map.end())
                    continue;
                vector<float> delta_positions;
                if (!accessor_float_read(model, target_position->second, 3, delta_positions, error))
                    return Primitive_Result::fail;
                if (delta_positions.size() / 3u != vertex_count)
                {
                    error = "形态目标位置数量与顶点数不符";
                    return Primitive_Result::fail;
                }
                vector<float> delta_normals;
                auto target_normal = target_map.find("NORMAL");
                if (target_normal != target_map.end())
                {
                    if (!accessor_float_read(model, target_normal->second, 3, delta_normals, error))
                        return Primitive_Result::fail;
                    if (delta_normals.size() / 3u != vertex_count)
                    {
                        error = "形态目标法线数量与顶点数不符";
                        return Primitive_Result::fail;
                    }
                }
                Morph_Target target;
                target.name = std::format("morph_{}", target_index);
                for (size_t vertex_index = 0; vertex_index < vertex_count; ++vertex_index)
                {
                    Morph_Delta delta;
                    delta.vertex_index = static_cast<uint32_t>(vertex_index);
                    for (int component = 0; component < 3; ++component)
                        delta.position[component] = delta_positions[vertex_index * 3u + static_cast<size_t>(component)];
                    if (!delta_normals.empty())
                        for (int component = 0; component < 3; ++component)
                            delta.normal[component] = delta_normals[vertex_index * 3u + static_cast<size_t>(component)];
                    //仅保留非零增量
                    bool nonzero = false;
                    for (int component = 0; component < 3; ++component)
                        if (delta.position[component] != 0.0f || delta.normal[component] != 0.0f)
                            nonzero = true;
                    if (nonzero)
                        target.deltas.push_back(delta);
                }
                out.morph_targets.push_back(std::move(target));
            }

            out.data = std::move(data);
            out.material = primitive.material;
            return Primitive_Result::ok;
        }

        //节点局部 TRS（优先原始 TRS；仅给 matrix 时分解）
        void node_trs_build(const tinygltf::Node& node, float translation[3], float rotation[4], float scale[3])
        {
            translation[0] = translation[1] = translation[2] = 0.0f;
            rotation[0] = rotation[1] = rotation[2] = 0.0f;
            rotation[3] = 1.0f;
            scale[0] = scale[1] = scale[2] = 1.0f;
            if (node.matrix.size() == 16)
            {
                const double m00 = node.matrix[0], m10 = node.matrix[1], m20 = node.matrix[2];
                const double m01 = node.matrix[4], m11 = node.matrix[5], m21 = node.matrix[6];
                const double m02 = node.matrix[8], m12 = node.matrix[9], m22 = node.matrix[10];
                translation[0] = static_cast<float>(node.matrix[12]);
                translation[1] = static_cast<float>(node.matrix[13]);
                translation[2] = static_cast<float>(node.matrix[14]);
                double sx = std::sqrt(m00 * m00 + m10 * m10 + m20 * m20);
                double sy = std::sqrt(m01 * m01 + m11 * m11 + m21 * m21);
                double sz = std::sqrt(m02 * m02 + m12 * m12 + m22 * m22);
                if (sx == 0.0)
                    sx = 1.0;
                if (sy == 0.0)
                    sy = 1.0;
                if (sz == 0.0)
                    sz = 1.0;
                scale[0] = static_cast<float>(sx);
                scale[1] = static_cast<float>(sy);
                scale[2] = static_cast<float>(sz);
                const double r00 = m00 / sx, r10 = m10 / sx, r20 = m20 / sx;
                const double r01 = m01 / sy, r11 = m11 / sy, r21 = m21 / sy;
                const double r02 = m02 / sz, r12 = m12 / sz, r22 = m22 / sz;
                const double trace = r00 + r11 + r22;
                double x = 0.0, y = 0.0, z = 0.0, w = 1.0;
                if (trace > 0.0)
                {
                    const double s = std::sqrt(trace + 1.0) * 2.0;
                    w = 0.25 * s;
                    x = (r21 - r12) / s;
                    y = (r02 - r20) / s;
                    z = (r10 - r01) / s;
                }
                else if (r00 > r11 && r00 > r22)
                {
                    const double s = std::sqrt(1.0 + r00 - r11 - r22) * 2.0;
                    w = (r21 - r12) / s;
                    x = 0.25 * s;
                    y = (r01 + r10) / s;
                    z = (r02 + r20) / s;
                }
                else if (r11 > r22)
                {
                    const double s = std::sqrt(1.0 + r11 - r00 - r22) * 2.0;
                    w = (r02 - r20) / s;
                    x = (r01 + r10) / s;
                    y = 0.25 * s;
                    z = (r12 + r21) / s;
                }
                else
                {
                    const double s = std::sqrt(1.0 + r22 - r00 - r11) * 2.0;
                    w = (r10 - r01) / s;
                    x = (r02 + r20) / s;
                    y = (r12 + r21) / s;
                    z = 0.25 * s;
                }
                const double length = std::sqrt(x * x + y * y + z * z + w * w);
                if (length > 0.0)
                {
                    rotation[0] = static_cast<float>(x / length);
                    rotation[1] = static_cast<float>(y / length);
                    rotation[2] = static_cast<float>(z / length);
                    rotation[3] = static_cast<float>(w / length);
                }
                return;
            }
            if (node.translation.size() == 3)
                for (size_t index = 0; index < 3; ++index)
                    translation[index] = static_cast<float>(node.translation[index]);
            if (node.rotation.size() == 4)
            {
                double x = node.rotation[0], y = node.rotation[1], z = node.rotation[2], w = node.rotation[3];
                const double length = std::sqrt(x * x + y * y + z * z + w * w);
                if (length > 0.0)
                {
                    rotation[0] = static_cast<float>(x / length);
                    rotation[1] = static_cast<float>(y / length);
                    rotation[2] = static_cast<float>(z / length);
                    rotation[3] = static_cast<float>(w / length);
                }
            }
            if (node.scale.size() == 3)
                for (size_t index = 0; index < 3; ++index)
                    scale[index] = static_cast<float>(node.scale[index]);
        }

        //读取访问器为 float（按访问器自身分量数；2026-12-18）
        bool accessor_float_read_auto(const tinygltf::Model& model, int accessor_index,
            vector<float>& out, string& error, int& components_out)
        {
            components_out = 0;
            if (accessor_index < 0 || static_cast<size_t>(accessor_index) >= model.accessors.size())
            {
                error = "访问器下标非法";
                return false;
            }
            components_out = type_components(model.accessors[static_cast<size_t>(accessor_index)].type);
            if (components_out <= 0)
            {
                error = "访问器类型非法";
                return false;
            }
            return accessor_float_read(model, accessor_index, components_out, out, error);
        }

        /*
        glTF 动画通道转换（2026-12-18）
        把采样器求值为从 0 秒起的关键帧：线性 / 阶跃直接采样，CUBICSPLINE 按 30Hz 采样线性化。
        */
        bool animation_channel_convert(const tinygltf::Model& model, const tinygltf::Animation& animation,
            const tinygltf::AnimationChannel& channel, int node_count, Gltf_Animation_Channel& out, string& error)
        {
            if (channel.sampler < 0 || static_cast<size_t>(channel.sampler) >= animation.samplers.size())
            {
                error = "动画采样器下标非法";
                return false;
            }
            if (channel.target_node < 0 || channel.target_node >= node_count)
            {
                error = "动画目标节点非法";
                return false;
            }
            const tinygltf::AnimationSampler& sampler = animation.samplers[static_cast<size_t>(channel.sampler)];
            vector<float> times;
            int time_components = 0;
            if (!accessor_float_read_auto(model, sampler.input, times, error, time_components)
                || time_components != 1 || times.empty())
            {
                if (error.empty())
                    error = "动画时间访问器非法";
                return false;
            }
            vector<float> output;
            int value_components = 0;
            if (!accessor_float_read_auto(model, sampler.output, output, error, value_components)
                || value_components <= 0)
                return false;
            //路径映射
            out.node = channel.target_node;
            if (channel.target_path == "rotation")
                out.path = Gltf_Animation_Path::Rotation;
            else if (channel.target_path == "scale")
                out.path = Gltf_Animation_Path::Scale;
            else if (channel.target_path == "weights")
                out.path = Gltf_Animation_Path::Weights;
            else
                out.path = Gltf_Animation_Path::Translation;
            //插值模式
            int interpolation = 0;
            if (sampler.interpolation == "STEP")
                interpolation = 1;
            else if (sampler.interpolation == "CUBICSPLINE")
                interpolation = 2;
            const int expected_components = out.path == Gltf_Animation_Path::Rotation ? 4 : 3;
            if (out.path != Gltf_Animation_Path::Weights && value_components != expected_components)
            {
                error = "动画输出分量数非法";
                return false;
            }
            const size_t key_count = times.size();
            if (out.path != Gltf_Animation_Path::Weights)
            {
                const size_t per_key = interpolation == 2 ? key_count * 3u : key_count;
                if (output.size() != per_key * static_cast<size_t>(value_components))
                {
                    error = "动画输出数量非法";
                    return false;
                }
            }
            else if (output.size() % key_count != 0u)
            {
                error = "形态权重输出数量非法";
                return false;
            }
            //权重每帧目标数量
            const size_t weight_stride = out.path == Gltf_Animation_Path::Weights
                ? output.size() / key_count : 0u;
            if (out.path == Gltf_Animation_Path::Weights && weight_stride == 0u)
            {
                error = "形态权重目标数量为零";
                return false;
            }
            //时间归一化到 0 起
            const float time_begin = times.front();
            const float time_end = times.back();
            const float duration = time_end > time_begin ? time_end - time_begin : 0.0f;
            vector<float> sample_times;
            if (duration <= 0.0f)
                sample_times.push_back(0.0f);
            else
            {
                const int sample_count = std::max(2, static_cast<int>(std::ceil(duration * 30.0f)) + 1);
                for (int sample = 0; sample < sample_count; ++sample)
                    sample_times.push_back(duration * static_cast<float>(sample)
                        / static_cast<float>(sample_count - 1));
            }
            const int stride = out.path == Gltf_Animation_Path::Weights
                ? static_cast<int>(weight_stride) : 4;
            out.value_stride = static_cast<uint32_t>(stride);
            //取原始关键帧值（part：0 = in-tangent、1 = value、2 = out-tangent；权重忽略 part）
            auto value_at = [&](size_t key, int component, int part) -> float
            {
                if (out.path == Gltf_Animation_Path::Weights)
                {
                    const size_t offset = key * weight_stride + static_cast<size_t>(component);
                    return offset < output.size() ? output[offset] : 0.0f;
                }
                size_t index = key;
                if (interpolation == 2)
                    index = key * 3u + static_cast<size_t>(part);
                const size_t offset = index * static_cast<size_t>(value_components) + static_cast<size_t>(component);
                return offset < output.size() ? output[offset] : 0.0f;
            };
            for (const float sample_time : sample_times)
            {
                out.times.push_back(sample_time);
                //定位左关键帧
                size_t left = 0;
                while (left + 1 < key_count && times[left + 1] - time_begin <= sample_time)
                    ++left;
                if (left + 1 >= key_count)
                {
                    //末帧
                    for (int component = 0; component < stride; ++component)
                        out.values.push_back(out.path == Gltf_Animation_Path::Weights
                            ? value_at(key_count - 1, component, 0) : value_at(key_count - 1, component, 1));
                    continue;
                }
                const float t0 = times[left] - time_begin;
                const float t1 = times[left + 1] - time_begin;
                const float span = t1 - t0;
                float alpha = span > 0.0f ? (sample_time - t0) / span : 0.0f;
                if (alpha < 0.0f)
                    alpha = 0.0f;
                if (alpha > 1.0f)
                    alpha = 1.0f;
                if (interpolation == 1)
                {
                    for (int component = 0; component < stride; ++component)
                        out.values.push_back(out.path == Gltf_Animation_Path::Weights
                            ? value_at(left, component, 0) : value_at(left, component, 1));
                }
                else if (interpolation == 2)
                {
                    const float s = alpha;
                    const float s2 = s * s;
                    const float s3 = s2 * s;
                    const float h00 = 2.0f * s3 - 3.0f * s2 + 1.0f;
                    const float h10 = s3 - 2.0f * s2 + s;
                    const float h01 = -2.0f * s3 + 3.0f * s2;
                    const float h11 = s3 - s2;
                    for (int component = 0; component < stride; ++component)
                    {
                        const float p0 = value_at(left, component, 1);
                        const float m0 = value_at(left, component, 2) * span;
                        const float p1 = value_at(left + 1, component, 1);
                        const float m1 = value_at(left + 1, component, 0) * span;
                        out.values.push_back(h00 * p0 + h10 * m0 + h01 * p1 + h11 * m1);
                    }
                }
                else
                {
                    for (int component = 0; component < stride; ++component)
                    {
                        const float v0 = out.path == Gltf_Animation_Path::Weights
                            ? value_at(left, component, 0) : value_at(left, component, 1);
                        const float v1 = out.path == Gltf_Animation_Path::Weights
                            ? value_at(left + 1, component, 0) : value_at(left + 1, component, 1);
                        out.values.push_back(v0 + (v1 - v0) * alpha);
                    }
                }
                //旋转四元数归一化
                if (out.path == Gltf_Animation_Path::Rotation)
                {
                    const size_t base = out.values.size() - 4u;
                    const float x = out.values[base];
                    const float y = out.values[base + 1u];
                    const float z = out.values[base + 2u];
                    const float w = out.values[base + 3u];
                    const float length = std::sqrt(x * x + y * y + z * z + w * w);
                    if (length > 0.0f)
                        for (int component = 0; component < 4; ++component)
                            out.values[base + static_cast<size_t>(component)] /= length;
                }
            }
            return true;
        }

        //alphaMode 文本 → 枚举（0 不透明 / 1 遮罩 / 2 混合）
        int alpha_mode_map(const string& mode)
        {
            if (mode == "MASK")
                return 1;
            if (mode == "BLEND")
                return 2;
            return 0;
        }
    }

    //第三方模型 → 引擎数据
    bool gltf_detail::model_convert(const tinygltf::Model& model, Gltf_Asset& receiver)
    {
        receiver = Gltf_Asset{};
        //不支持的必需扩展（Draco 压缩网格已支持，其余仍拒绝）
        for (const string& extension : model.extensionsRequired)
        {
            if (extension == draco_extension_name)
                continue;
            logger.warn("Gltf_Loader:: 不支持的必需扩展（{}）", extension);
            return false;
        }
        //集合数量超限
        if (model.nodes.size() > gltf_detail::max_objects
            || model.meshes.size() > gltf_detail::max_objects
            || model.materials.size() > gltf_detail::max_objects
            || model.textures.size() > gltf_detail::max_objects
            || model.images.size() > gltf_detail::max_objects
            || model.samplers.size() > gltf_detail::max_objects
            || model.scenes.size() > gltf_detail::max_objects)
        {
            logger.warn("Gltf_Loader::集合数量超限");
            return false;
        }

        // ---------- 采样器 ----------
        receiver.samplers.resize(model.samplers.size());
        for (size_t index = 0; index < model.samplers.size(); ++index)
        {
            const tinygltf::Sampler& sampler = model.samplers[index];
            Gltf_Sampler& target = receiver.samplers[index];
            target.mag_filter = sampler.magFilter;
            target.min_filter = sampler.minFilter;
            target.wrap_s = sampler.wrapS;
            target.wrap_t = sampler.wrapT;
        }

        // ---------- 图像引用 ----------
        receiver.images.resize(model.images.size());
        for (size_t index = 0; index < model.images.size(); ++index)
        {
            const tinygltf::Image& image = model.images[index];
            Gltf_Image& target = receiver.images[index];
            target.name = image.name;
            target.uri = image.uri;
            target.mime_type = image.mimeType;
            target.buffer_view = image.bufferView;
            //内嵌图像的 bufferView 必须合法
            if (target.buffer_view >= 0
                && static_cast<size_t>(target.buffer_view) >= model.bufferViews.size())
            {
                logger.warn("Gltf_Loader::图像 bufferView 非法");
                return false;
            }
            //内嵌图像字节（bufferView 切片；越界按空处理，由调用方按外部路径或失败回退）
            if (target.buffer_view >= 0)
            {
                const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(target.buffer_view)];
                if (view.buffer >= 0 && static_cast<size_t>(view.buffer) < model.buffers.size())
                {
                    const vector<unsigned char>& buffer = model.buffers[static_cast<size_t>(view.buffer)].data;
                    if (view.byteOffset <= buffer.size()
                        && view.byteLength <= buffer.size() - view.byteOffset)
                    {
                        target.embedded_bytes.assign(
                            buffer.begin() + static_cast<std::ptrdiff_t>(view.byteOffset),
                            buffer.begin() + static_cast<std::ptrdiff_t>(view.byteOffset + view.byteLength));
                    }
                }
            }
        }

        // ---------- 纹理 ----------
        receiver.textures.resize(model.textures.size());
        for (size_t index = 0; index < model.textures.size(); ++index)
        {
            const tinygltf::Texture& texture = model.textures[index];
            Gltf_Texture& target = receiver.textures[index];
            target.source = texture.source;
            target.sampler = texture.sampler;
            //图像 / 采样器下标必须合法
            if (target.source >= 0
                && static_cast<size_t>(target.source) >= receiver.images.size())
            {
                logger.warn("Gltf_Loader::纹理 source 非法");
                return false;
            }
            if (target.sampler >= 0
                && static_cast<size_t>(target.sampler) >= receiver.samplers.size())
            {
                logger.warn("Gltf_Loader::纹理 sampler 非法");
                return false;
            }
        }

        // ---------- 材质 ----------
        receiver.materials.resize(model.materials.size());
        for (size_t index = 0; index < model.materials.size(); ++index)
        {
            const tinygltf::Material& material = model.materials[index];
            Gltf_Material& target = receiver.materials[index];
            target.name = material.name;
            //基础颜色
            if (material.pbrMetallicRoughness.baseColorFactor.size() == 4)
                for (size_t component = 0; component < 4; ++component)
                    target.base_color[component] = static_cast<float>(
                        material.pbrMetallicRoughness.baseColorFactor[component]);
            //金属度 / 粗糙度
            target.metallic = static_cast<float>(
                material.pbrMetallicRoughness.metallicFactor);
            target.roughness = static_cast<float>(
                material.pbrMetallicRoughness.roughnessFactor);
            //自发光
            if (material.emissiveFactor.size() == 3)
                for (size_t component = 0; component < 3; ++component)
                    target.emissive[component] = static_cast<float>(
                        material.emissiveFactor[component]);
            //透明模式
            target.alpha_mode = alpha_mode_map(material.alphaMode);
            target.alpha_cutoff = static_cast<float>(material.alphaCutoff);
            target.double_sided = material.doubleSided;
            //贴图引用与强度
            target.base_color_texture = material.pbrMetallicRoughness.baseColorTexture.index;
            target.metallic_roughness_texture =
                material.pbrMetallicRoughness.metallicRoughnessTexture.index;
            target.normal_texture = material.normalTexture.index;
            target.normal_scale = static_cast<float>(material.normalTexture.scale);
            target.occlusion_texture = material.occlusionTexture.index;
            target.occlusion_strength = static_cast<float>(
                material.occlusionTexture.strength);
            target.emissive_texture = material.emissiveTexture.index;
            //贴图下标必须合法
            const int texture_indices[5] = { target.base_color_texture,
                target.metallic_roughness_texture, target.normal_texture,
                target.occlusion_texture, target.emissive_texture };
            for (const int texture_index : texture_indices)
            {
                if (texture_index >= 0
                    && static_cast<size_t>(texture_index) >= receiver.textures.size())
                {
                    logger.warn("Gltf_Loader::材质贴图下标非法");
                    return false;
                }
            }
        }

        // ---------- 网格 ----------
        receiver.meshes.resize(model.meshes.size());
        for (size_t index = 0; index < model.meshes.size(); ++index)
        {
            const tinygltf::Mesh& mesh = model.meshes[index];
            Gltf_Mesh& target = receiver.meshes[index];
            target.name = mesh.name;
            target.weights.reserve(mesh.weights.size());
            for (double weight : mesh.weights)
                target.weights.push_back(static_cast<float>(weight));
            target.primitives.reserve(mesh.primitives.size());
            for (const tinygltf::Primitive& primitive : mesh.primitives)
            {
                //材质下标必须合法
                if (primitive.material >= 0
                    && static_cast<size_t>(primitive.material) >= receiver.materials.size())
                {
                    logger.warn("Gltf_Loader::图元材质下标非法");
                    return false;
                }
                Gltf_Primitive converted;
                string error;
                const Primitive_Result result = primitive_convert(model, primitive,
                    converted, error);
                //数据非法：整份失败
                if (result == Primitive_Result::fail)
                {
                    logger.warn("Gltf_Loader::图元数据非法：{}", error);
                    return false;
                }
                //不支持的图元：跳过
                if (result == Primitive_Result::skip)
                    continue;
                //记录 Draco 压缩标记
                if (draco_extension_get(primitive) != nullptr)
                    receiver.draco_compressed = true;
                target.primitives.push_back(std::move(converted));
            }
        }

        // ---------- 蒙皮（2026-12-18） ----------
        receiver.skins.resize(model.skins.size());
        for (size_t index = 0; index < model.skins.size(); ++index)
        {
            const tinygltf::Skin& skin = model.skins[index];
            Gltf_Skin& target = receiver.skins[index];
            target.name = skin.name;
            target.skeleton = skin.skeleton;
            target.joints = skin.joints;
            for (const int joint : target.joints)
            {
                if (joint < 0 || static_cast<size_t>(joint) >= model.nodes.size())
                {
                    logger.warn("Gltf_Loader::蒙皮关节下标非法");
                    return false;
                }
            }
            //逆绑定矩阵（每关节 16 浮点，列主序）
            if (skin.inverseBindMatrices >= 0)
            {
                vector<float> matrices;
                string error;
                if (!accessor_float_read(model, skin.inverseBindMatrices, 16, matrices, error))
                {
                    logger.warn("Gltf_Loader::蒙皮逆绑定矩阵读取失败：{}", error);
                    return false;
                }
                if (matrices.size() != target.joints.size() * 16u)
                {
                    logger.warn("Gltf_Loader::蒙皮逆绑定矩阵数量与关节数不符");
                    return false;
                }
                target.inverse_bind_matrices = std::move(matrices);
            }
        }

        // ---------- 节点 ----------
        receiver.nodes.resize(model.nodes.size());
        for (size_t index = 0; index < model.nodes.size(); ++index)
        {
            const tinygltf::Node& node = model.nodes[index];
            Gltf_Node& target = receiver.nodes[index];
            target.name = node.name;
            //网格引用
            target.mesh = node.mesh;
            if (target.mesh >= 0
                && static_cast<size_t>(target.mesh) >= receiver.meshes.size())
            {
                logger.warn("Gltf_Loader::节点网格下标非法");
                return false;
            }
            //蒙皮引用（2026-12-18）
            target.skin = node.skin;
            if (target.skin >= 0
                && static_cast<size_t>(target.skin) >= model.skins.size())
            {
                logger.warn("Gltf_Loader::节点蒙皮下标非法");
                return false;
            }
            //节点形态权重
            target.weights.reserve(node.weights.size());
            for (double weight : node.weights)
                target.weights.push_back(static_cast<float>(weight));
            //局部 TRS（供骨架转换使用）
            node_trs_build(node, target.translation, target.rotation, target.scale);
            //子节点引用
            target.children = node.children;
            for (const int child : target.children)
            {
                if (child < 0 || static_cast<size_t>(child) >= receiver.nodes.size())
                {
                    logger.warn("Gltf_Loader::节点子下标非法");
                    return false;
                }
            }
            //变换数组长度必须合法
            if ((node.matrix.size() != 0 && node.matrix.size() != 16)
                || (node.translation.size() != 0 && node.translation.size() != 3)
                || (node.rotation.size() != 0 && node.rotation.size() != 4)
                || (node.scale.size() != 0 && node.scale.size() != 3))
            {
                logger.warn("Gltf_Loader::节点变换数组长度非法");
                return false;
            }
            node_matrix_build(node, target.matrix);
        }
        //父节点回填（同一节点只允许一个父节点）
        for (size_t parent = 0; parent < receiver.nodes.size(); ++parent)
        {
            for (const int child : receiver.nodes[parent].children)
            {
                //自引用或重复父节点
                if (static_cast<size_t>(child) == parent
                    || receiver.nodes[child].parent != -1)
                {
                    logger.warn("Gltf_Loader::节点层级非法（自引用或重复父节点）");
                    return false;
                }
                receiver.nodes[child].parent = static_cast<int>(parent);
            }
        }

        // ---------- 动画（2026-12-18） ----------
        receiver.animations.resize(model.animations.size());
        for (size_t index = 0; index < model.animations.size(); ++index)
        {
            const tinygltf::Animation& animation = model.animations[index];
            Gltf_Animation& target = receiver.animations[index];
            target.name = animation.name.empty() ? std::format("anim_{}", index) : animation.name;
            target.channels.reserve(animation.channels.size());
            for (const tinygltf::AnimationChannel& channel : animation.channels)
            {
                Gltf_Animation_Channel converted;
                string error;
                if (!animation_channel_convert(model, animation, channel,
                    static_cast<int>(receiver.nodes.size()), converted, error))
                {
                    logger.warn("Gltf_Loader::动画通道非法：{}", error);
                    return false;
                }
                target.channels.push_back(std::move(converted));
            }
        }

        // ---------- 场景 ----------
        receiver.scenes.resize(model.scenes.size());
        for (size_t index = 0; index < model.scenes.size(); ++index)
        {
            const tinygltf::Scene& scene = model.scenes[index];
            Gltf_Scene& target = receiver.scenes[index];
            target.name = scene.name;
            target.nodes = scene.nodes;
            for (const int node : target.nodes)
            {
                if (node < 0 || static_cast<size_t>(node) >= receiver.nodes.size())
                {
                    logger.warn("Gltf_Loader::场景根节点下标非法");
                    return false;
                }
            }
        }
        //默认场景
        if (model.defaultScene >= 0
            && static_cast<size_t>(model.defaultScene) >= receiver.scenes.size())
        {
            logger.warn("Gltf_Loader::默认场景下标非法");
            return false;
        }
        receiver.default_scene = model.defaultScene;
        return true;
    }
}
