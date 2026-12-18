//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//路径字符串转换（UTF-8 ↔ 文件系统路径）
#include "src/detail/methods/路径字符串转换.h"
//文件路径校验、体量获取与整文件读取
#include "src/detail/methods/文件路径可用性校验.h"
//日志系统
#include "src/log/日志系统运行包.h"
//ufbx 声明（第三方仅本实现单元包含，不进入对外头）
#include "external/ufbx/ufbx.h"

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //ufbx 字符串转标准字符串
        string text_from_ufbx(const ufbx_string& text)
        {
            //空串或空指针
            if (text.data == nullptr || text.length == 0)
                return string();
            return string(text.data, text.length);
        }

        //ufbx 字节块转字节数组
        vector<uint8_t> bytes_from_blob(const ufbx_blob& blob)
        {
            //空块
            if (blob.data == nullptr || blob.size == 0)
                return vector<uint8_t>();
            const uint8_t* begin = static_cast<const uint8_t*>(blob.data);
            return vector<uint8_t>(begin, begin + blob.size);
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

        //数值夹到 [0, 1]
        float clamp_unit(float value)
        {
            if (!std::isfinite(value))
                return 0.0f;
            if (value < 0.0f)
                return 0.0f;
            if (value > 1.0f)
                return 1.0f;
            return value;
        }

        //按文件头魔数或扩展名推断图像 MIME
        string mime_guess(const vector<uint8_t>& bytes, const string& path)
        {
            //PNG 魔数
            static const uint8_t png_magic[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
            if (bytes.size() >= 8 && std::memcmp(bytes.data(), png_magic, 8) == 0)
                return "image/png";
            //JPEG 魔数
            if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF)
                return "image/jpeg";
            //扩展名兜底
            string extension = path;
            const size_t cut = extension.find_last_of('.');
            if (cut == string::npos)
                return "application/octet-stream";
            extension = extension.substr(cut + 1);
            for (char& ch : extension)
                if (ch >= 'A' && ch <= 'Z')
                    ch = static_cast<char>(ch - 'A' + 'a');
            if (extension == "png")
                return "image/png";
            if (extension == "jpg" || extension == "jpeg")
                return "image/jpeg";
            if (extension == "tga")
                return "image/x-tga";
            if (extension == "bmp")
                return "image/bmp";
            return "application/octet-stream";
        }

        //ufbx 4x3 仿射矩阵转列主序 4x4（引擎骨骼逆绑定矩阵口径）
        void matrix_to_column_major(const ufbx_matrix& source, float target[16])
        {
            //第一列（X 基向量）
            target[0] = source.m00;
            target[1] = source.m10;
            target[2] = source.m20;
            target[3] = 0.0f;
            //第二列（Y 基向量）
            target[4] = source.m01;
            target[5] = source.m11;
            target[6] = source.m21;
            target[7] = 0.0f;
            //第三列（Z 基向量）
            target[8] = source.m02;
            target[9] = source.m12;
            target[10] = source.m22;
            target[11] = 0.0f;
            //第四列（平移）
            target[12] = source.m03;
            target[13] = source.m13;
            target[14] = source.m23;
            target[15] = 1.0f;
        }

        //用 ufbx 矩阵变换点
        ufbx_vec3 matrix_point(const ufbx_matrix& matrix, const ufbx_vec3& point)
        {
            ufbx_vec3 result{};
            result.x = matrix.m00 * point.x + matrix.m01 * point.y + matrix.m02 * point.z + matrix.m03;
            result.y = matrix.m10 * point.x + matrix.m11 * point.y + matrix.m12 * point.z + matrix.m13;
            result.z = matrix.m20 * point.x + matrix.m21 * point.y + matrix.m22 * point.z + matrix.m23;
            return result;
        }

        //用 ufbx 矩阵变换方向（只取线性部分）
        ufbx_vec3 matrix_direction(const ufbx_matrix& matrix, const ufbx_vec3& direction)
        {
            ufbx_vec3 result{};
            result.x = matrix.m00 * direction.x + matrix.m01 * direction.y + matrix.m02 * direction.z;
            result.y = matrix.m10 * direction.x + matrix.m11 * direction.y + matrix.m12 * direction.z;
            result.z = matrix.m20 * direction.x + matrix.m21 * direction.y + matrix.m22 * direction.z;
            return result;
        }

        //方向向量单位化（零向量回落 Z 轴）
        void direction_normalize(float value[3])
        {
            const float length = std::sqrt(value[0] * value[0] + value[1] * value[1] + value[2] * value[2]);
            if (length > 0.0f && std::isfinite(length))
            {
                value[0] /= length;
                value[1] /= length;
                value[2] /= length;
                return;
            }
            value[0] = 0.0f;
            value[1] = 0.0f;
            value[2] = 1.0f;
        }

        /*
        坐标轴换算（2026-12-18）
        把 FBX 原始坐标轴映射到引擎口径（右手 Y-up：right=+X / up=+Y / front=+Z）；
        R = [right up front]^T，行列式为 -1 时说明文件为左手系，需要翻转三角形绕序。
        */
        struct Axis_Transform
        {
            //是否启用（单位阵时为假）
            bool active = false;
            //是否翻转三角形绕序
            bool flip_winding = false;
            //换算矩阵（行主序 3x3）
            float matrix[3][3] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
        };

        //坐标轴枚举转单位向量
        bool axis_vector(ufbx_coordinate_axis axis, float out[3])
        {
            out[0] = 0.0f;
            out[1] = 0.0f;
            out[2] = 0.0f;
            switch (axis)
            {
            case UFBX_COORDINATE_AXIS_POSITIVE_X: out[0] = 1.0f; return true;
            case UFBX_COORDINATE_AXIS_NEGATIVE_X: out[0] = -1.0f; return true;
            case UFBX_COORDINATE_AXIS_POSITIVE_Y: out[1] = 1.0f; return true;
            case UFBX_COORDINATE_AXIS_NEGATIVE_Y: out[1] = -1.0f; return true;
            case UFBX_COORDINATE_AXIS_POSITIVE_Z: out[2] = 1.0f; return true;
            case UFBX_COORDINATE_AXIS_NEGATIVE_Z: out[2] = -1.0f; return true;
            default: return false;
            }
        }

        //按场景坐标轴构建换算
        Axis_Transform axis_transform_build(const ufbx_scene* scene, bool enabled)
        {
            Axis_Transform result;
            //未启用
            if (!enabled)
                return result;
            float right[3] = {};
            float up[3] = {};
            float front[3] = {};
            if (!axis_vector(scene->settings.axes.right, right) || !axis_vector(scene->settings.axes.up, up)
                || !axis_vector(scene->settings.axes.front, front))
                return result;
            //列向量组成的基矩阵 M 的转置即换算矩阵 R
            const float m[3][3] = {
                { right[0], up[0], front[0] },
                { right[1], up[1], front[1] },
                { right[2], up[2], front[2] } };
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    result.matrix[row][column] = m[column][row];
            //行列式判定左手系
            const float determinant = result.matrix[0][0] * (result.matrix[1][1] * result.matrix[2][2]
                - result.matrix[1][2] * result.matrix[2][1])
                - result.matrix[0][1] * (result.matrix[1][0] * result.matrix[2][2]
                    - result.matrix[1][2] * result.matrix[2][0])
                + result.matrix[0][2] * (result.matrix[1][0] * result.matrix[2][1]
                    - result.matrix[1][1] * result.matrix[2][0]);
            result.flip_winding = determinant < 0.0f;
            //检查是否已是单位阵
            bool identity = true;
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                {
                    const float expected = row == column ? 1.0f : 0.0f;
                    if (std::fabs(result.matrix[row][column] - expected) > 1e-5f)
                        identity = false;
                }
            result.active = !identity;
            return result;
        }

        //换算矩阵作用于位置 / 方向向量
        void axis_point(const Axis_Transform& axis, float value[3])
        {
            //未启用
            if (!axis.active)
                return;
            const float x = value[0];
            const float y = value[1];
            const float z = value[2];
            value[0] = axis.matrix[0][0] * x + axis.matrix[0][1] * y + axis.matrix[0][2] * z;
            value[1] = axis.matrix[1][0] * x + axis.matrix[1][1] * y + axis.matrix[1][2] * z;
            value[2] = axis.matrix[2][0] * x + axis.matrix[2][1] * y + axis.matrix[2][2] * z;
        }

        //四元数转 3x3 旋转矩阵
        void quat_to_matrix(const float q[4], float m[3][3])
        {
            const float x = q[0];
            const float y = q[1];
            const float z = q[2];
            const float w = q[3];
            m[0][0] = 1.0f - 2.0f * (y * y + z * z);
            m[0][1] = 2.0f * (x * y - z * w);
            m[0][2] = 2.0f * (x * z + y * w);
            m[1][0] = 2.0f * (x * y + z * w);
            m[1][1] = 1.0f - 2.0f * (x * x + z * z);
            m[1][2] = 2.0f * (y * z - x * w);
            m[2][0] = 2.0f * (x * z - y * w);
            m[2][1] = 2.0f * (y * z + x * w);
            m[2][2] = 1.0f - 2.0f * (x * x + y * y);
        }

        //3x3 旋转矩阵转四元数（xyzw）
        void matrix_to_quat(const float m[3][3], float q[4])
        {
            const float trace = m[0][0] + m[1][1] + m[2][2];
            if (trace > 0.0f)
            {
                const float s = std::sqrt(trace + 1.0f) * 2.0f;
                q[3] = 0.25f * s;
                q[0] = (m[2][1] - m[1][2]) / s;
                q[1] = (m[0][2] - m[2][0]) / s;
                q[2] = (m[1][0] - m[0][1]) / s;
            }
            else if (m[0][0] > m[1][1] && m[0][0] > m[2][2])
            {
                const float s = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2.0f;
                q[3] = (m[2][1] - m[1][2]) / s;
                q[0] = 0.25f * s;
                q[1] = (m[0][1] + m[1][0]) / s;
                q[2] = (m[0][2] + m[2][0]) / s;
            }
            else if (m[1][1] > m[2][2])
            {
                const float s = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2.0f;
                q[3] = (m[0][2] - m[2][0]) / s;
                q[0] = (m[0][1] + m[1][0]) / s;
                q[1] = 0.25f * s;
                q[2] = (m[1][2] + m[2][1]) / s;
            }
            else
            {
                const float s = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2.0f;
                q[3] = (m[1][0] - m[0][1]) / s;
                q[0] = (m[0][2] + m[2][0]) / s;
                q[1] = (m[1][2] + m[2][1]) / s;
                q[2] = 0.25f * s;
            }
            const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
            if (length > 0.0f && std::isfinite(length))
                for (int component = 0; component < 4; ++component)
                    q[component] /= length;
        }

        //换算矩阵共轭作用于四元数：q' = R * q * R^T
        void axis_quat(const Axis_Transform& axis, float q[4])
        {
            //未启用
            if (!axis.active)
                return;
            float rotation[3][3] = {};
            quat_to_matrix(q, rotation);
            float temp[3][3] = {};
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    for (int k = 0; k < 3; ++k)
                        temp[row][column] += axis.matrix[row][k] * rotation[k][column];
            float result[3][3] = {};
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column)
                    for (int k = 0; k < 3; ++k)
                        result[row][column] += temp[row][k] * axis.matrix[column][k];
            matrix_to_quat(result, q);
        }

        //换算矩阵左乘列主序 4x4（线性部分与平移）
        void axis_matrix_left(const Axis_Transform& axis, float m[16])
        {
            //未启用
            if (!axis.active)
                return;
            float source[3][4] = {};
            for (int column = 0; column < 4; ++column)
                for (int row = 0; row < 3; ++row)
                    source[row][column] = m[column * 4 + row];
            for (int column = 0; column < 4; ++column)
                for (int row = 0; row < 3; ++row)
                {
                    float sum = 0.0f;
                    for (int k = 0; k < 3; ++k)
                        sum += axis.matrix[row][k] * source[k][column];
                    m[column * 4 + row] = sum;
                }
        }

        //解析贴图引用下标（分层纹理回退到首个文件层）
        int texture_index_resolve(const ufbx_texture* texture,
            const unordered_map<const ufbx_texture*, int>& texture_map)
        {
            //无贴图
            if (texture == nullptr)
                return -1;
            auto it = texture_map.find(texture);
            if (it != texture_map.end())
                return it->second;
            //分层纹理：取首个文件层
            if (texture->file_textures.count > 0 && texture->file_textures.data != nullptr)
            {
                auto layer_it = texture_map.find(texture->file_textures.data[0]);
                if (layer_it != texture_map.end())
                    return layer_it->second;
            }
            return -1;
        }

        //收集纹理
        void textures_collect(const ufbx_scene* scene, Fbx_Asset& asset,
            unordered_map<const ufbx_texture*, int>& texture_map)
        {
            for (size_t index = 0; index < scene->textures.count; ++index)
            {
                const ufbx_texture* source = scene->textures.data[index];
                //空项跳过
                if (source == nullptr)
                    continue;
                Fbx_Texture texture;
                texture.name = text_from_ufbx(source->name);
                //外部相对路径（优先 relative_filename）
                string relative = text_from_ufbx(source->relative_filename);
                if (relative.empty())
                    relative = text_from_ufbx(source->filename);
                path_slash_normalize(relative);
                texture.relative_path = relative;
                //内嵌图像字节
                texture.embedded_bytes = bytes_from_blob(source->content);
                if (!texture.embedded_bytes.empty())
                    texture.mime_type = mime_guess(texture.embedded_bytes, relative);
                texture_map.emplace(source, static_cast<int>(asset.textures.size()));
                asset.textures.push_back(std::move(texture));
            }
        }

        //提取单个材质
        Fbx_Material material_extract(const ufbx_material* source,
            const unordered_map<const ufbx_texture*, int>& texture_map)
        {
            Fbx_Material material;
            material.name = text_from_ufbx(source->name);

            //基础颜色：优先 PBR 基础色，回退 FBX 漫反射色
            if (source->pbr.base_color.has_value)
            {
                const ufbx_vec4 color = source->pbr.base_color.value_vec4;
                material.base_color[0] = color.x;
                material.base_color[1] = color.y;
                material.base_color[2] = color.z;
                material.base_color[3] = color.w;
            }
            else if (source->fbx.diffuse_color.has_value)
            {
                const ufbx_vec3 color = source->fbx.diffuse_color.value_vec3;
                material.base_color[0] = color.x;
                material.base_color[1] = color.y;
                material.base_color[2] = color.z;
                material.base_color[3] = 1.0f;
            }

            //金属度与粗糙度
            if (source->pbr.metalness.has_value)
                material.metallic = clamp_unit(static_cast<float>(source->pbr.metalness.value_real));
            if (source->pbr.roughness.has_value)
                material.roughness = clamp_unit(static_cast<float>(source->pbr.roughness.value_real));

            //自发光颜色
            if (source->pbr.emission_color.has_value)
            {
                const ufbx_vec3 color = source->pbr.emission_color.value_vec3;
                material.emissive[0] = color.x;
                material.emissive[1] = color.y;
                material.emissive[2] = color.z;
            }
            else if (source->fbx.emission_color.has_value)
            {
                const ufbx_vec3 color = source->fbx.emission_color.value_vec3;
                material.emissive[0] = color.x;
                material.emissive[1] = color.y;
                material.emissive[2] = color.z;
            }

            //透明模式（基础色 alpha、不透明度贴图 / 系数、FBX 透明系数任一命中即按混合）
            bool transparent = material.base_color[3] < 0.999f;
            if (source->pbr.opacity.texture != nullptr)
                transparent = true;
            if (source->pbr.opacity.has_value && source->pbr.opacity.value_real < 0.999)
                transparent = true;
            if (source->fbx.transparency_factor.has_value &&
                source->fbx.transparency_factor.value_real > 0.001)
                transparent = true;
            material.alpha_mode = transparent ? 2 : 0;

            //双面
            material.double_sided = source->features.double_sided.enabled;

            //各贴图引用下标
            const ufbx_texture* base_color = source->pbr.base_color.texture != nullptr
                ? source->pbr.base_color.texture : source->fbx.diffuse_color.texture;
            material.base_color_texture = texture_index_resolve(base_color, texture_map);

            const ufbx_texture* normal = source->pbr.normal_map.texture;
            if (normal == nullptr)
                normal = source->fbx.normal_map.texture;
            if (normal == nullptr)
                normal = source->fbx.bump.texture;
            material.normal_texture = texture_index_resolve(normal, texture_map);

            material.metallic_texture = texture_index_resolve(source->pbr.metalness.texture, texture_map);
            material.roughness_texture = texture_index_resolve(source->pbr.roughness.texture, texture_map);

            material.occlusion_texture = texture_index_resolve(source->pbr.ambient_occlusion.texture, texture_map);

            const ufbx_texture* emissive = source->pbr.emission_color.texture != nullptr
                ? source->pbr.emission_color.texture : source->fbx.emission_color.texture;
            material.emissive_texture = texture_index_resolve(emissive, texture_map);
            return material;
        }

        /*
        构建骨架（骨骼节点 ＋ 蒙皮簇骨骼节点 ＋ 其祖先）
        按节点深度升序登记，保证父下标小于自身下标；骨骼名重复时追加序号保证唯一。
        */
        bool skeleton_build(const ufbx_scene* scene, double unit_scale, const Axis_Transform& axis,
            Fbx_Asset& asset, unordered_map<const ufbx_node*, int32_t>& bone_map)
        {
            //候选节点集合与簇映射
            std::unordered_set<const ufbx_node*> selected;
            unordered_map<const ufbx_node*, const ufbx_skin_cluster*> cluster_of;
            for (size_t index = 0; index < scene->nodes.count; ++index)
            {
                const ufbx_node* node = scene->nodes.data[index];
                if (node == nullptr || node->is_root)
                    continue;
                if (node->bone != nullptr)
                    selected.insert(node);
            }
            for (size_t index = 0; index < scene->skin_clusters.count; ++index)
            {
                const ufbx_skin_cluster* cluster = scene->skin_clusters.data[index];
                if (cluster == nullptr || cluster->bone_node == nullptr)
                    continue;
                selected.insert(cluster->bone_node);
                cluster_of.emplace(cluster->bone_node, cluster);
            }
            //无骨骼节点
            if (selected.empty())
                return true;

            //补齐祖先节点
            vector<const ufbx_node*> nodes;
            nodes.reserve(selected.size());
            for (const ufbx_node* node : selected)
                nodes.push_back(node);
            for (size_t index = 0; index < nodes.size(); ++index)
            {
                const ufbx_node* parent = nodes[index]->parent;
                if (parent != nullptr && !parent->is_root && selected.insert(parent).second)
                    nodes.push_back(parent);
            }

            //按深度升序（父先于子）
            std::sort(nodes.begin(), nodes.end(), [](const ufbx_node* left, const ufbx_node* right)
            {
                if (left->node_depth != right->node_depth)
                    return left->node_depth < right->node_depth;
                return left->element_id < right->element_id;
            });

            //逐节点登记骨骼
            std::unordered_set<string> used_names;
            asset.bones.reserve(nodes.size());
            for (size_t index = 0; index < nodes.size(); ++index)
            {
                const ufbx_node* node = nodes[index];
                Fbx_Bone bone;
                //骨骼名（空名兜底；重名追加序号）
                bone.name = text_from_ufbx(node->name);
                if (bone.name.empty())
                    bone.name = std::format("bone_{}", index);
                if (!used_names.insert(bone.name).second)
                {
                    const string base = bone.name;
                    uint32_t suffix = 1;
                    do
                    {
                        bone.name = std::format("{}_{}", base, suffix);
                        suffix += 1;
                    } while (!used_names.insert(bone.name).second);
                }
                //父下标
                if (node->parent != nullptr && !node->parent->is_root)
                {
                    auto parent_it = bone_map.find(node->parent);
                    if (parent_it != bone_map.end())
                        bone.parent = parent_it->second;
                }
                //局部绑定变换（平移按单位归一化缩放）
                bone.bind_translation[0] = static_cast<float>(node->local_transform.translation.x * unit_scale);
                bone.bind_translation[1] = static_cast<float>(node->local_transform.translation.y * unit_scale);
                bone.bind_translation[2] = static_cast<float>(node->local_transform.translation.z * unit_scale);
                bone.bind_rotation[0] = static_cast<float>(node->local_transform.rotation.x);
                bone.bind_rotation[1] = static_cast<float>(node->local_transform.rotation.y);
                bone.bind_rotation[2] = static_cast<float>(node->local_transform.rotation.z);
                bone.bind_rotation[3] = static_cast<float>(node->local_transform.rotation.w);
                bone.bind_scale[0] = static_cast<float>(node->local_transform.scale.x);
                bone.bind_scale[1] = static_cast<float>(node->local_transform.scale.y);
                bone.bind_scale[2] = static_cast<float>(node->local_transform.scale.z);
                //轴归一化：局部平移旋转共轭
                axis_point(axis, bone.bind_translation);
                axis_quat(axis, bone.bind_rotation);
                //逆绑定矩阵（蒙皮簇的几何到骨骼矩阵；无簇保持单位阵）
                auto cluster_it = cluster_of.find(node);
                if (cluster_it != cluster_of.end())
                {
                    matrix_to_column_major(cluster_it->second->geometry_to_bone, bone.inverse_bind);
                    //单位归一化：左乘均匀缩放 S（前三行（含平移列）按比例缩放，底行保持不变）
                    if (unit_scale != 1.0)
                    {
                        for (size_t component = 0; component < 16; ++component)
                        {
                            if (component % 4 == 3)
                                continue;
                            bone.inverse_bind[component] = static_cast<float>(
                                static_cast<double>(bone.inverse_bind[component]) * unit_scale);
                        }
                    }
                    //轴归一化：逆绑定矩阵左乘 R
                    axis_matrix_left(axis, bone.inverse_bind);
                }
                bone_map.emplace(node, static_cast<int32_t>(asset.bones.size()));
                asset.bones.push_back(std::move(bone));
            }
            return true;
        }

        //单个图元构造器（材质全局下标分组）
        struct Primitive_Builder
        {
            //待输出图元
            Fbx_Primitive primitive;
            //网格索引 → 图元顶点下标
            unordered_map<uint32_t, uint32_t> remap;
            //图元顶点下标 → 逻辑顶点下标（形态目标映射用）
            vector<uint32_t> logical_vertices;
        };

        /*
        提取单个节点网格
        按面材质分组为图元；静态图元烘焙节点几何世界变换，蒙皮图元保留局部坐标（由逆绑定矩阵承载绑定姿态）。
        */
        bool mesh_extract(const ufbx_node* node, double unit_scale, const Axis_Transform& axis,
            Fbx_Asset& asset, const unordered_map<const ufbx_material*, int>& material_map,
            const unordered_map<const ufbx_node*, int32_t>& bone_map, Fbx_Mesh& mesh_out)
        {
            const ufbx_mesh* mesh = node->mesh;
            //网格名（节点名优先）
            mesh_out.name = text_from_ufbx(node->name);
            if (mesh_out.name.empty())
                mesh_out.name = text_from_ufbx(mesh->name);

            //节点网格材质列表（节点实例材质优先）
            const ufbx_material_list& materials = node->materials.count > 0
                ? node->materials : mesh->materials;
            //首个蒙皮变形器
            const ufbx_skin_deformer* skin = mesh->skin_deformers.count > 0
                ? mesh->skin_deformers.data[0] : nullptr;
            //是否蒙皮（需蒙皮变形器 ＋ 骨骼映射）
            const bool skinned = skin != nullptr && skin->vertices.count > 0
                && skin->weights.count > 0 && skin->clusters.count > 0 && !bone_map.empty();
            //法线与 UV 是否存在
            const bool has_normals = mesh->vertex_normal.exists
                && mesh->vertex_normal.indices.count > 0;
            const bool has_uv = mesh->vertex_uv.exists && mesh->vertex_uv.indices.count > 0;
            //静态图元烘焙节点世界变换
            const bool bake_transform = !skinned;

            //图元分组（按首次出现顺序）
            vector<int> group_order;
            unordered_map<int, Primitive_Builder> groups;
            //三角化缓冲（max_face_triangles × 3 保证足够）
            vector<uint32_t> triangle_buffer;
            triangle_buffer.resize(std::max<size_t>(mesh->max_face_triangles, 1) * 3);

            for (size_t face_index = 0; face_index < mesh->faces.count; ++face_index)
            {
                const ufbx_face face = mesh->faces.data[face_index];
                //少于三个顶点的面跳过
                if (face.num_indices < 3)
                    continue;
                //面材质下标（解析为资产全局材质下标）
                int material_index = -1;
                if (mesh->face_material.count > face_index)
                {
                    const uint32_t local_material = mesh->face_material.data[face_index];
                    if (local_material < materials.count)
                    {
                        auto material_it = material_map.find(materials.data[local_material]);
                        if (material_it != material_map.end())
                            material_index = material_it->second;
                    }
                }
                //取或建图元
                auto group_it = groups.find(material_index);
                if (group_it == groups.end())
                {
                    Primitive_Builder builder;
                    builder.primitive.material = material_index;
                    builder.primitive.bone_count = skinned
                        ? static_cast<uint32_t>(asset.bones.size()) : 0;
                    group_order.push_back(material_index);
                    group_it = groups.emplace(material_index, std::move(builder)).first;
                }
                Primitive_Builder& builder = group_it->second;

                //三角化当前面（返回三角形数，缓冲内为 3 × 三角形数 个网格索引）
                const uint32_t triangle_count = ufbx_triangulate_face(triangle_buffer.data(),
                    triangle_buffer.size(), mesh, face);
                for (uint32_t triangle = 0; triangle < triangle_count; ++triangle)
                {
                    for (uint32_t corner = 0; corner < 3; ++corner)
                    {
                        const uint32_t mesh_index = triangle_buffer[triangle * 3 + corner];
                        //网格索引 → 图元顶点下标
                        uint32_t vertex_index = 0;
                        auto remap_it = builder.remap.find(mesh_index);
                        if (remap_it != builder.remap.end())
                            vertex_index = remap_it->second;
                        else
                        {
                            vertex_index = static_cast<uint32_t>(builder.primitive.data.vertices.size());
                            //逻辑顶点下标（网格索引 → 逻辑顶点；形态目标映射用）
                            uint32_t logical_vertex = mesh_index;
                            if (mesh->vertex_indices.count > mesh_index)
                                logical_vertex = mesh->vertex_indices.data[mesh_index];
                            //位置（静态图元烘焙节点世界变换后按单位归一化缩放与轴归一化）
                            ufbx_vec3 position = ufbx_get_vertex_vec3(&mesh->vertex_position, mesh_index);
                            float position_values[3] = {
                                static_cast<float>(position.x),
                                static_cast<float>(position.y),
                                static_cast<float>(position.z) };
                            if (bake_transform)
                            {
                                position = matrix_point(node->geometry_to_world, position);
                                position_values[0] = static_cast<float>(static_cast<double>(position.x) * unit_scale);
                                position_values[1] = static_cast<float>(static_cast<double>(position.y) * unit_scale);
                                position_values[2] = static_cast<float>(static_cast<double>(position.z) * unit_scale);
                                axis_point(axis, position_values);
                            }
                            //法线
                            ufbx_vec3 normal{};
                            normal.x = 0.0f;
                            normal.y = 0.0f;
                            normal.z = 0.0f;
                            float normal_values[3] = { 0.0f, 0.0f, 0.0f };
                            if (has_normals)
                            {
                                normal = ufbx_get_vertex_vec3(&mesh->vertex_normal, mesh_index);
                                normal_values[0] = static_cast<float>(normal.x);
                                normal_values[1] = static_cast<float>(normal.y);
                                normal_values[2] = static_cast<float>(normal.z);
                                if (bake_transform)
                                {
                                    normal = matrix_direction(node->geometry_to_world, normal);
                                    normal_values[0] = static_cast<float>(normal.x);
                                    normal_values[1] = static_cast<float>(normal.y);
                                    normal_values[2] = static_cast<float>(normal.z);
                                    const float length = std::sqrt(normal_values[0] * normal_values[0]
                                        + normal_values[1] * normal_values[1] + normal_values[2] * normal_values[2]);
                                    if (length > 0.0f && std::isfinite(length))
                                    {
                                        normal_values[0] /= length;
                                        normal_values[1] /= length;
                                        normal_values[2] /= length;
                                    }
                                    axis_point(axis, normal_values);
                                }
                            }
                            //UV（缺 UV 填 0）
                            float uv[2] = { 0.0f, 0.0f };
                            if (has_uv)
                            {
                                const ufbx_vec2 source_uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, mesh_index);
                                uv[0] = static_cast<float>(source_uv.x);
                                uv[1] = static_cast<float>(source_uv.y);
                            }
                            //静态顶点
                            Vertex vertex{};
                            for (size_t component = 0; component < 3; ++component)
                            {
                                vertex.position[component] = position_values[component];
                                vertex.normal[component] = normal_values[component];
                            }
                            vertex.uv[0] = uv[0];
                            vertex.uv[1] = uv[1];
                            builder.primitive.data.vertices.push_back(vertex);
                            builder.logical_vertices.push_back(logical_vertex);

                            //蒙皮顶点
                            if (skinned)
                            {
                                Skinned_Vertex skinned_vertex{};
                                for (size_t component = 0; component < 3; ++component)
                                {
                                    skinned_vertex.position[component] = vertex.position[component];
                                    skinned_vertex.normal[component] = vertex.normal[component];
                                }
                                skinned_vertex.uv[0] = uv[0];
                                skinned_vertex.uv[1] = uv[1];
                                //取最多四个有效权重（按权重降序裁剪）
                                vector<std::pair<float, uint16_t>> candidates;
                                if (logical_vertex < skin->vertices.count)
                                {
                                    const ufbx_skin_vertex& vertex_skin = skin->vertices.data[logical_vertex];
                                    for (uint32_t weight_offset = 0; weight_offset < vertex_skin.num_weights; ++weight_offset)
                                    {
                                        const uint32_t weight_index = vertex_skin.weight_begin + weight_offset;
                                        //权重越界终止
                                        if (weight_index >= skin->weights.count)
                                            break;
                                        const ufbx_skin_weight& weight = skin->weights.data[weight_index];
                                        //簇越界跳过
                                        if (weight.cluster_index >= skin->clusters.count)
                                            continue;
                                        const ufbx_skin_cluster* cluster = skin->clusters.data[weight.cluster_index];
                                        if (cluster == nullptr || cluster->bone_node == nullptr)
                                            continue;
                                        //骨骼映射未命中跳过
                                        auto bone_it = bone_map.find(cluster->bone_node);
                                        if (bone_it == bone_map.end())
                                            continue;
                                        const float value = static_cast<float>(weight.weight);
                                        if (!std::isfinite(value) || value <= 0.0f)
                                            continue;
                                        candidates.emplace_back(value, static_cast<uint16_t>(bone_it->second));
                                    }
                                }
                                //按权重降序取前四
                                std::sort(candidates.begin(), candidates.end(),
                                    [](const std::pair<float, uint16_t>& left, const std::pair<float, uint16_t>& right)
                                    {
                                        return left.first > right.first;
                                    });
                                const size_t keep_count = std::min<size_t>(candidates.size(), 4);
                                float total_weight = 0.0f;
                                for (size_t keep = 0; keep < keep_count; ++keep)
                                    total_weight += candidates[keep].first;
                                //无有效权重回落单关节绑定
                                if (keep_count == 0 || total_weight <= 0.0f)
                                {
                                    skinned_vertex.joint[0] = 0;
                                    skinned_vertex.weight[0] = 65535;
                                }
                                else
                                {
                                    uint32_t accumulated = 0;
                                    for (size_t keep = 0; keep < keep_count; ++keep)
                                    {
                                        const float normalized = candidates[keep].first / total_weight;
                                        const uint16_t encoded = static_cast<uint16_t>(
                                            std::min(65535.0f, normalized * 65535.0f + 0.5f));
                                        skinned_vertex.joint[keep] = candidates[keep].second;
                                        skinned_vertex.weight[keep] = encoded;
                                        accumulated += encoded;
                                    }
                                    //舍入误差归入首槽，保证权重和恰为 65535
                                    if (accumulated != 65535)
                                    {
                                        int32_t adjusted = static_cast<int32_t>(skinned_vertex.weight[0])
                                            + (65535 - static_cast<int32_t>(accumulated));
                                        if (adjusted < 0)
                                            adjusted = 0;
                                        if (adjusted > 65535)
                                            adjusted = 65535;
                                        skinned_vertex.weight[0] = static_cast<uint16_t>(adjusted);
                                    }
                                }
                                builder.primitive.skinned_vertices.push_back(skinned_vertex);
                            }
                            builder.remap.emplace(mesh_index, vertex_index);
                        }
                        builder.primitive.data.indices.push_back(vertex_index);
                    }
                }
            }

            //逐图元补法线并输出
            for (int material_index : group_order)
            {
                Fbx_Primitive& primitive = groups[material_index].primitive;
                //空图元跳过
                if (primitive.data.vertices.empty() || primitive.data.indices.empty())
                    continue;
                //缺法线时按三角形面积加权补齐（与 OBJ 解析器同口径）
                if (!has_normals)
                {
                    vector<float> accumulated(primitive.data.vertices.size() * 3, 0.0f);
                    for (size_t index = 0; index + 2 < primitive.data.indices.size(); index += 3)
                    {
                        const uint32_t i0 = primitive.data.indices[index];
                        const uint32_t i1 = primitive.data.indices[index + 1];
                        const uint32_t i2 = primitive.data.indices[index + 2];
                        const Vertex& v0 = primitive.data.vertices[i0];
                        const Vertex& v1 = primitive.data.vertices[i1];
                        const Vertex& v2 = primitive.data.vertices[i2];
                        const float edge1[3] = {
                            v1.position[0] - v0.position[0],
                            v1.position[1] - v0.position[1],
                            v1.position[2] - v0.position[2] };
                        const float edge2[3] = {
                            v2.position[0] - v0.position[0],
                            v2.position[1] - v0.position[1],
                            v2.position[2] - v0.position[2] };
                        const float face_normal[3] = {
                            edge1[1] * edge2[2] - edge1[2] * edge2[1],
                            edge1[2] * edge2[0] - edge1[0] * edge2[2],
                            edge1[0] * edge2[1] - edge1[1] * edge2[0] };
                        for (uint32_t corner : { i0, i1, i2 })
                        {
                            accumulated[corner * 3 + 0] += face_normal[0];
                            accumulated[corner * 3 + 1] += face_normal[1];
                            accumulated[corner * 3 + 2] += face_normal[2];
                        }
                    }
                    for (size_t index = 0; index < primitive.data.vertices.size(); ++index)
                    {
                        float normal[3] = {
                            accumulated[index * 3 + 0],
                            accumulated[index * 3 + 1],
                            accumulated[index * 3 + 2] };
                        direction_normalize(normal);
                        for (size_t component = 0; component < 3; ++component)
                        {
                            primitive.data.vertices[index].normal[component] = normal[component];
                            if (skinned)
                                primitive.skinned_vertices[index].normal[component] = normal[component];
                        }
                    }
                }
                mesh_out.primitives.push_back(std::move(primitive));
            }

            //轴归一化（左手系）翻转三角形绕序
            if (axis.flip_winding)
            {
                for (Fbx_Primitive& primitive : mesh_out.primitives)
                {
                    for (size_t index = 0; index + 2 < primitive.data.indices.size(); index += 3)
                        std::swap(primitive.data.indices[index + 1], primitive.data.indices[index + 2]);
                }
            }

            /*
            形态目标提取（2026-12-18）
            按变形器通道收集稀疏顶点增量；全局顶点下标与图元拼接顺序一致（与渲染层合并口径对齐）。
            静态网格的增量按节点世界线性变换、单位缩放与轴归一化变换；蒙皮网格增量保持局部空间。
            */
            if (mesh->blend_deformers.count > 0)
            {
                //逻辑顶点 → 全局顶点下标集合
                unordered_map<uint32_t, vector<uint32_t>> global_map;
                uint32_t global_base = 0;
                for (int material_index : group_order)
                {
                    const Primitive_Builder& builder = groups[material_index];
                    if (builder.primitive.data.vertices.empty())
                        continue;
                    for (size_t vertex = 0; vertex < builder.logical_vertices.size(); ++vertex)
                        global_map[builder.logical_vertices[vertex]].push_back(
                            global_base + static_cast<uint32_t>(vertex));
                    global_base += static_cast<uint32_t>(builder.primitive.data.vertices.size());
                }
                //逐变形器通道
                for (size_t deformer_index = 0; deformer_index < mesh->blend_deformers.count; ++deformer_index)
                {
                    const ufbx_blend_deformer* deformer = mesh->blend_deformers.data[deformer_index];
                    if (deformer == nullptr)
                        continue;
                    for (size_t channel_index = 0; channel_index < deformer->channels.count; ++channel_index)
                    {
                        const ufbx_blend_channel* channel = deformer->channels.data[channel_index];
                        if (channel == nullptr)
                            continue;
                        const ufbx_blend_shape* shape = channel->target_shape;
                        if (shape == nullptr && channel->keyframes.count > 0)
                            shape = channel->keyframes.data[0].shape;
                        if (shape == nullptr)
                            continue;
                        Morph_Target target;
                        target.name = text_from_ufbx(channel->name);
                        if (target.name.empty())
                            target.name = text_from_ufbx(shape->name);
                        if (target.name.empty())
                            target.name = std::format("morph_{}", channel_index);
                        target.default_weight = static_cast<float>(channel->weight);
                        //偏移遍历
                        for (size_t offset_index = 0; offset_index < shape->num_offsets; ++offset_index)
                        {
                            const uint32_t logical = offset_index < shape->offset_vertices.count
                                ? shape->offset_vertices.data[offset_index] : 0u;
                            auto found = global_map.find(logical);
                            if (found == global_map.end())
                                continue;
                            ufbx_vec3 position_offset{};
                            position_offset.x = 0.0f;
                            position_offset.y = 0.0f;
                            position_offset.z = 0.0f;
                            if (offset_index < shape->position_offsets.count)
                                position_offset = shape->position_offsets.data[offset_index];
                            ufbx_vec3 normal_offset{};
                            normal_offset.x = 0.0f;
                            normal_offset.y = 0.0f;
                            normal_offset.z = 0.0f;
                            if (offset_index < shape->normal_offsets.count)
                                normal_offset = shape->normal_offsets.data[offset_index];
                            float delta_position[3] = {
                                static_cast<float>(position_offset.x),
                                static_cast<float>(position_offset.y),
                                static_cast<float>(position_offset.z) };
                            float delta_normal[3] = {
                                static_cast<float>(normal_offset.x),
                                static_cast<float>(normal_offset.y),
                                static_cast<float>(normal_offset.z) };
                            if (bake_transform)
                            {
                                //静态网格：与顶点同口径变换
                                const ufbx_vec3 world_position = matrix_direction(node->geometry_to_world, position_offset);
                                delta_position[0] = static_cast<float>(static_cast<double>(world_position.x) * unit_scale);
                                delta_position[1] = static_cast<float>(static_cast<double>(world_position.y) * unit_scale);
                                delta_position[2] = static_cast<float>(static_cast<double>(world_position.z) * unit_scale);
                                axis_point(axis, delta_position);
                                const ufbx_vec3 world_normal = matrix_direction(node->geometry_to_world, normal_offset);
                                delta_normal[0] = static_cast<float>(world_normal.x);
                                delta_normal[1] = static_cast<float>(world_normal.y);
                                delta_normal[2] = static_cast<float>(world_normal.z);
                                axis_point(axis, delta_normal);
                            }
                            for (uint32_t vertex : found->second)
                            {
                                Morph_Delta delta;
                                delta.vertex_index = vertex;
                                for (size_t component = 0; component < 3; ++component)
                                {
                                    delta.position[component] = delta_position[component];
                                    delta.normal[component] = delta_normal[component];
                                }
                                target.deltas.push_back(delta);
                            }
                        }
                        if (!target.deltas.empty())
                            mesh_out.morph_targets.push_back(std::move(target));
                    }
                }
            }
            return true;
        }

        //追加 vec3 通道轨道（时间转秒、严格递增；重复时间以较晚关键帧覆盖；平移通道按单位归一化缩放）
        bool track_append_vec3(Fbx_Animation& animation, const string& bone_name, Fbx_Channel channel,
            const ufbx_baked_vec3* keys, size_t count, float& max_time, double unit_scale,
            const Axis_Transform& axis)
        {
            Fbx_Animation_Track track;
            track.bone = bone_name;
            track.channel = channel;
            float last_time = -1.0f;
            for (size_t index = 0; index < count; ++index)
            {
                const double raw_time = keys[index].time;
                if (!std::isfinite(raw_time))
                    continue;
                const float time = raw_time < 0.0 ? 0.0f : static_cast<float>(raw_time);
                if (!std::isfinite(time))
                    continue;
                const double value_scale = channel == Fbx_Channel::Translation ? unit_scale : 1.0;
                float value[4] = {
                    static_cast<float>(keys[index].value.x * value_scale),
                    static_cast<float>(keys[index].value.y * value_scale),
                    static_cast<float>(keys[index].value.z * value_scale),
                    0.0f };
                if (!std::isfinite(value[0]) || !std::isfinite(value[1]) || !std::isfinite(value[2]))
                    continue;
                //平移通道做轴归一化
                if (channel == Fbx_Channel::Translation)
                    axis_point(axis, value);
                //重复时间覆盖末帧，更早时间丢弃
                if (!track.keys.empty() && time <= last_time)
                {
                    if (time == last_time)
                        for (size_t component = 0; component < 4; ++component)
                            track.keys.back().value[component] = value[component];
                    continue;
                }
                Fbx_Animation_Key key;
                key.time = time;
                for (size_t component = 0; component < 4; ++component)
                    key.value[component] = value[component];
                track.keys.push_back(key);
                last_time = time;
                if (time > max_time)
                    max_time = time;
            }
            if (track.keys.empty())
                return false;
            animation.tracks.push_back(std::move(track));
            return true;
        }

        //追加四元数旋转通道轨道（值序 xyzw）
        bool track_append_quat(Fbx_Animation& animation, const string& bone_name, Fbx_Channel channel,
            const ufbx_baked_quat* keys, size_t count, float& max_time, const Axis_Transform& axis)
        {
            Fbx_Animation_Track track;
            track.bone = bone_name;
            track.channel = channel;
            float last_time = -1.0f;
            for (size_t index = 0; index < count; ++index)
            {
                const double raw_time = keys[index].time;
                if (!std::isfinite(raw_time))
                    continue;
                const float time = raw_time < 0.0 ? 0.0f : static_cast<float>(raw_time);
                if (!std::isfinite(time))
                    continue;
                float value[4] = {
                    static_cast<float>(keys[index].value.x),
                    static_cast<float>(keys[index].value.y),
                    static_cast<float>(keys[index].value.z),
                    static_cast<float>(keys[index].value.w) };
                if (!std::isfinite(value[0]) || !std::isfinite(value[1])
                    || !std::isfinite(value[2]) || !std::isfinite(value[3]))
                    continue;
                //旋转通道做轴归一化（共轭）
                if (channel == Fbx_Channel::Rotation)
                    axis_quat(axis, value);
                //重复时间覆盖末帧，更早时间丢弃
                if (!track.keys.empty() && time <= last_time)
                {
                    if (time == last_time)
                        for (size_t component = 0; component < 4; ++component)
                            track.keys.back().value[component] = value[component];
                    continue;
                }
                Fbx_Animation_Key key;
                key.time = time;
                for (size_t component = 0; component < 4; ++component)
                    key.value[component] = value[component];
                track.keys.push_back(key);
                last_time = time;
                if (time > max_time)
                    max_time = time;
            }
            if (track.keys.empty())
                return false;
            animation.tracks.push_back(std::move(track));
            return true;
        }

        /*
        提取动画（逐动画栈烘焙为线性关键帧）
        trim_start_time 把各段起点归零；烘焙失败或时长非法返回假（整体拒绝，不做部分构建）。
        */
        bool animations_extract(const ufbx_scene* scene, double unit_scale, const Axis_Transform& axis,
            float animation_fps, vector<Fbx_Animation>& animations_out)
        {
            //采样率兜底（非法值回落 30 FPS）
            const float fps = (std::isfinite(animation_fps) && animation_fps > 0.0f && animation_fps <= 240.0f)
                ? animation_fps : 30.0f;
            for (size_t stack_index = 0; stack_index < scene->anim_stacks.count; ++stack_index)
            {
                const ufbx_anim_stack* stack = scene->anim_stacks.data[stack_index];
                //空栈或时间范围非法（结束不晚于开始）跳过
                if (stack == nullptr || stack->anim == nullptr)
                    continue;
                if (!(stack->time_end > stack->time_begin))
                    continue;

                //烘焙选项：起点归零、按配置帧率重采样、启用关键帧精简
                ufbx_bake_opts bake_opts{};
                bake_opts.trim_start_time = true;
                bake_opts.resample_rate = static_cast<double>(fps);
                bake_opts.key_reduction_enabled = true;
                bake_opts.key_reduction_rotation = true;
                ufbx_error error{};
                ufbx_baked_anim* baked = ufbx_bake_anim(scene, stack->anim, &bake_opts, &error);
                if (baked == nullptr)
                {
                    logger.warn("Fbx_Loader:: 动画 {} 烘焙失败（{}）",
                        text_from_ufbx(stack->name), text_from_ufbx(error.description));
                    return false;
                }
                std::unique_ptr<ufbx_baked_anim, void(*)(ufbx_baked_anim*)> baked_guard(
                    baked, ufbx_free_baked_anim);

                Fbx_Animation animation;
                animation.name = text_from_ufbx(stack->name);
                if (animation.name.empty())
                    animation.name = std::format("anim_{}", stack_index);
                float max_time = 0.0f;
                //逐烘焙节点生成轨道
                for (size_t node_index = 0; node_index < baked->nodes.count; ++node_index)
                {
                    const ufbx_baked_node& baked_node = baked->nodes.data[node_index];
                    //节点下标越界跳过
                    if (baked_node.typed_id >= scene->nodes.count)
                        continue;
                    const ufbx_node* node = scene->nodes.data[baked_node.typed_id];
                    if (node == nullptr || node->is_root)
                        continue;
                    const string bone_name = text_from_ufbx(node->name);
                    if (bone_name.empty())
                        continue;
                    track_append_vec3(animation, bone_name, Fbx_Channel::Translation,
                        baked_node.translation_keys.data, baked_node.translation_keys.count, max_time,
                        unit_scale, axis);
                    track_append_quat(animation, bone_name, Fbx_Channel::Rotation,
                        baked_node.rotation_keys.data, baked_node.rotation_keys.count, max_time, axis);
                    track_append_vec3(animation, bone_name, Fbx_Channel::Scale,
                        baked_node.scale_keys.data, baked_node.scale_keys.count, max_time, 1.0, axis);
                }
                //形态目标权重轨道（按配置帧率采样 blend 通道；仅保留权重有变化的通道）
                if (scene->blend_channels.count > 0)
                {
                    const float duration_range = static_cast<float>(stack->time_end - stack->time_begin);
                    if (duration_range > 0.0f)
                    {
                        const uint32_t sample_count = std::max(2u,
                            static_cast<uint32_t>(std::ceil(duration_range * fps)) + 1u);
                        for (size_t channel_index = 0; channel_index < scene->blend_channels.count; ++channel_index)
                        {
                            const ufbx_blend_channel* channel = scene->blend_channels.data[channel_index];
                            if (channel == nullptr)
                                continue;
                            Fbx_Animation_Track track;
                            track.bone = text_from_ufbx(channel->name);
                            if (track.bone.empty())
                                track.bone = std::format("morph_{}", channel_index);
                            track.channel = Fbx_Channel::Morph;
                            float min_weight = 1.0e30f;
                            float max_weight = -1.0e30f;
                            for (uint32_t sample = 0; sample < sample_count; ++sample)
                            {
                                const float sample_time = duration_range * static_cast<float>(sample)
                                    / static_cast<float>(sample_count - 1);
                                const float weight = static_cast<float>(ufbx_evaluate_blend_weight(
                                    stack->anim, channel, stack->time_begin + sample_time));
                                if (!std::isfinite(weight))
                                    continue;
                                Fbx_Animation_Key key;
                                key.time = sample_time;
                                key.value[0] = weight;
                                track.keys.push_back(key);
                                min_weight = std::min(min_weight, weight);
                                max_weight = std::max(max_weight, weight);
                            }
                            //仅保留有变化的轨道
                            if (!track.keys.empty() && max_weight - min_weight > 1.0e-4f)
                            {
                                const float last_time = track.keys.back().time;
                                animation.tracks.push_back(std::move(track));
                                if (last_time > max_time)
                                    max_time = last_time;
                            }
                        }
                    }
                }

                //时长取烘焙播放时长与最大关键帧时间较大者
                float duration = static_cast<float>(baked->playback_duration);
                if (!std::isfinite(duration) || duration < 0.0f)
                    duration = 0.0f;
                if (duration < max_time)
                    duration = max_time;
                //无关键帧轨道跳过；有轨道但时长非法整体拒绝
                if (animation.tracks.empty())
                    continue;
                if (duration <= 0.0f)
                {
                    logger.warn("Fbx_Loader:: 动画 {} 时长非法", animation.name);
                    return false;
                }
                animation.duration = duration;
                animations_out.push_back(std::move(animation));
            }
            return true;
        }
    }

    //加载 FBX 文件
    bool Fbx_Loader::load_file(const string& path, Fbx_Asset& receiver, const Fbx_Load_Options& options)
    {
        //先清空输出（任何失败路径都保持空）
        receiver = Fbx_Asset{};
        //路径为空
        if (path.empty())
        {
            logger.warn("Fbx_Loader:: FBX 路径为空");
            return false;
        }
        //路径有效性
        if (!detail::path_check(path))
            return false;
        //文件体量检查
        uintmax_t file_size = 0;
        error_code error_info;
        if (!detail::file_size_get(path, file_size, error_info)
            || file_size == 0 || file_size > options.file_size_limit)
        {
            logger.warn("Fbx_Loader:: FBX 文件体量非法（{} 字节）", file_size);
            return false;
        }
        //整文件读取（按 UTF-8 路径，避免 CRT 本地编码问题）
        vector<unsigned char> bytes;
        if (!detail::file_read_whole(path, bytes, error_info) || bytes.empty())
        {
            logger.warn("Fbx_Loader:: FBX 文件读取失败（{}）", path);
            return false;
        }

        //ufbx 内存解析（不自动读取外部文件）
        ufbx_load_opts load_opts{};
        load_opts.ignore_animation = !options.load_animation;
        load_opts.load_external_files = false;
        load_opts.clean_skin_weights = true;
        load_opts.use_blender_pbr_material = true;
        ufbx_error parse_error{};
        ufbx_scene* scene = ufbx_load_memory(bytes.data(), bytes.size(), &load_opts, &parse_error);
        if (scene == nullptr)
        {
            logger.warn("Fbx_Loader:: FBX 解析失败（{}：{}）", path, text_from_ufbx(parse_error.description));
            return false;
        }
        std::unique_ptr<ufbx_scene, void(*)(ufbx_scene*)> scene_guard(scene, ufbx_free_scene);

        //单位归一化比例（1 世界单位 = unit_meters 米；目标为 1 米，坐标乘 unit_meters）
        double unit_scale = 1.0;
        if (options.normalize_units)
        {
            const double unit_meters = static_cast<double>(scene->settings.unit_meters);
            if (std::isfinite(unit_meters) && unit_meters > 0.0)
                unit_scale = unit_meters;
        }

        //坐标轴换算（默认关闭；开启时按场景原始坐标轴映射到引擎右手 Y-up）
        const Axis_Transform axis = axis_transform_build(scene, options.normalize_axes);

        Fbx_Asset asset;
        //纹理
        unordered_map<const ufbx_texture*, int> texture_map;
        textures_collect(scene, asset, texture_map);
        //材质
        unordered_map<const ufbx_material*, int> material_map;
        for (size_t index = 0; index < scene->materials.count; ++index)
        {
            const ufbx_material* source = scene->materials.data[index];
            if (source == nullptr)
                continue;
            material_map.emplace(source, static_cast<int>(asset.materials.size()));
            asset.materials.push_back(material_extract(source, texture_map));
        }
        //骨架
        unordered_map<const ufbx_node*, int32_t> bone_map;
        if (options.load_skeleton)
        {
            if (!skeleton_build(scene, unit_scale, axis, asset, bone_map))
                return false;
        }
        //网格（逐节点提取）
        for (size_t index = 0; index < scene->nodes.count; ++index)
        {
            const ufbx_node* node = scene->nodes.data[index];
            if (node == nullptr || node->is_root || node->mesh == nullptr
                || node->is_geometry_transform_helper)
                continue;
            Fbx_Mesh mesh;
            if (!mesh_extract(node, unit_scale, axis, asset, material_map, bone_map, mesh))
                return false;
            if (!mesh.primitives.empty())
                asset.meshes.push_back(std::move(mesh));
        }
        //动画
        if (options.load_animation)
        {
            if (!animations_extract(scene, unit_scale, axis, options.animation_fps, asset.animations))
                return false;
        }

        //骨架父下标校验（父须先于子）
        for (size_t index = 0; index < asset.bones.size(); ++index)
        {
            const Fbx_Bone& bone = asset.bones[index];
            if (bone.parent < -1 || bone.parent >= static_cast<int32_t>(index))
            {
                logger.warn("Fbx_Loader:: 骨骼 {} 父下标 {} 越界", bone.name, bone.parent);
                return false;
            }
        }
        //空内容拒绝（无网格、无骨架、无动画）
        if (asset.meshes.empty() && asset.bones.empty() && asset.animations.empty())
        {
            logger.warn("Fbx_Loader:: FBX 不含可用内容（{}）", path);
            return false;
        }
        receiver = std::move(asset);
        return true;
    }
}
