//获取 glTF 渲染加载声明
#include "src/render/Asset/渲染gltf加载.h"
//获取模块局部命名空间使用
#include "src/render/Asset/局部命名空间使用.h"
//获取图像加载器（内嵌图像内存解码 / 外部图像解码）
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"
//获取系统层 glTF 骨架转换
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/gltf骨架转换.h"
//获取单演员骨骼数上限
#include "src/render/Animation/动画数据.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace
	{
		//取文件所在目录（保留末尾分隔符；无目录返回空串）
		string gltf_directory_of(const string& path)
		{
			const size_t cut = path.find_last_of("/\\");
			if (cut == string::npos)
				return string();
			return path.substr(0, cut + 1);
		}

		//URI 归一化（反斜杠转正斜杠、解码 %20、去掉前导 "./"）
		string gltf_uri_normalize(const string& uri)
		{
			string text = uri;
			for (char& ch : text)
				if (ch == '\\')
					ch = '/';
			const string escaped = "%20";
			size_t position = 0;
			while ((position = text.find(escaped, position)) != string::npos)
			{
				text.replace(position, escaped.size(), " ");
				position += 1;
			}
			while (text.rfind("./", 0) == 0)
				text = text.substr(2);
			return text;
		}

		//相对路径拼接到基准目录（绝对路径原样返回）
		string gltf_path_join(const string& base_dir, const string& relative)
		{
			if (relative.empty())
				return string();
			if (relative.size() >= 2 && relative[1] == ':')
				return relative;
			if (relative[0] == '/' || relative[0] == '\\')
				return relative;
			return base_dir + relative;
		}

		//列主序矩阵相乘：out = left × right
		void gltf_matrix_mul(const float left[16], const float right[16], float out[16])
		{
			for (int column = 0; column < 4; ++column)
			{
				for (int row = 0; row < 4; ++row)
				{
					double sum = 0.0;
					for (int k = 0; k < 4; ++k)
						sum += static_cast<double>(left[k * 4 + row]) * static_cast<double>(right[column * 4 + k]);
					out[column * 4 + row] = static_cast<float>(sum);
				}
			}
		}

		//列主序矩阵变换点
		void gltf_matrix_point(const float matrix[16], const float point[3], float out[3])
		{
			out[0] = matrix[0] * point[0] + matrix[4] * point[1] + matrix[8] * point[2] + matrix[12];
			out[1] = matrix[1] * point[0] + matrix[5] * point[1] + matrix[9] * point[2] + matrix[13];
			out[2] = matrix[2] * point[0] + matrix[6] * point[1] + matrix[10] * point[2] + matrix[14];
		}

		//列主序矩阵变换方向（只取线性部分）
		void gltf_matrix_direction(const float matrix[16], const float direction[3], float out[3])
		{
			out[0] = matrix[0] * direction[0] + matrix[4] * direction[1] + matrix[8] * direction[2];
			out[1] = matrix[1] * direction[0] + matrix[5] * direction[1] + matrix[9] * direction[2];
			out[2] = matrix[2] * direction[0] + matrix[6] * direction[1] + matrix[10] * direction[2];
		}

		//方向向量单位化（零向量回落 +Z）
		void gltf_direction_normalize(float value[3])
		{
			const float length = std::sqrt(value[0] * value[0] + value[1] * value[1] + value[2] * value[2]);
			if (length > 1.0e-8f && std::isfinite(length))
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

		//数值夹到 [0, 1]
		float gltf_clamp_unit(float value)
		{
			if (!std::isfinite(value))
				return 0.0f;
			if (value < 0.0f)
				return 0.0f;
			if (value > 1.0f)
				return 1.0f;
			return value;
		}

		//节点世界矩阵求值（按 parent 链累乘；检测环）
		bool gltf_node_world_get(const Gltf_Asset& asset, int node_index, vector<float>& cache,
			vector<uint8_t>& state, float out[16])
		{
			if (node_index < 0 || static_cast<size_t>(node_index) >= asset.nodes.size())
				return false;
			const size_t offset = static_cast<size_t>(node_index) * 16;
			if (state[node_index] == 2)
			{
				for (size_t index = 0; index < 16; ++index)
					out[index] = cache[offset + index];
				return true;
			}
			//环检测
			if (state[node_index] == 1)
				return false;
			state[node_index] = 1;
			const Gltf_Node& node = asset.nodes[node_index];
			if (node.parent >= 0)
			{
				float parent_world[16] = {};
				if (!gltf_node_world_get(asset, node.parent, cache, state, parent_world))
					return false;
				gltf_matrix_mul(parent_world, node.matrix, out);
			}
			else
			{
				for (size_t index = 0; index < 16; ++index)
					out[index] = node.matrix[index];
			}
			for (size_t index = 0; index < 16; ++index)
				cache[offset + index] = out[index];
			state[node_index] = 2;
			return true;
		}

		//把单个图元按世界矩阵追加到合并网格
		void gltf_primitive_append(const Gltf_Primitive& primitive, const float world[16],
			Mesh_Data& merged, vector<Mesh_Section>& sections)
		{
			const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
			const uint32_t first_index = static_cast<uint32_t>(merged.indices.size());
			for (const Vertex& source : primitive.data.vertices)
			{
				Vertex vertex = source;
				float position[3] = {};
				gltf_matrix_point(world, source.position, position);
				float normal[3] = {};
				gltf_matrix_direction(world, source.normal, normal);
				gltf_direction_normalize(normal);
				for (size_t component = 0; component < 3; ++component)
				{
					vertex.position[component] = position[component];
					vertex.normal[component] = normal[component];
				}
				merged.vertices.push_back(vertex);
			}
			for (uint32_t index : primitive.data.indices)
				merged.indices.push_back(base_vertex + index);
			Mesh_Section section;
			section.first_index = first_index;
			section.index_count = static_cast<uint32_t>(primitive.data.indices.size());
			section.material = primitive.material >= 0 ? static_cast<uint32_t>(primitive.material) : 0u;
			sections.push_back(section);
		}

		//glTF 图像与纹理加载辅助（一次构建内共享句柄并记录已建纹理）
		struct Gltf_Texture_Loader
		{
			//目标渲染器
			Renderer* renderer = nullptr;
			//解析结果
			const Gltf_Asset* asset = nullptr;
			//外部图像基准目录
			string base_dir;
			//本次已建纹理（失败回退与输出用）
			vector<uint64_t> created;
			//图像下标 → 纹理句柄（0 表示失败）
			std::unordered_map<int, uint64_t> image_handles;
			//金属度粗糙度贴图下标 → 拆分后的（粗糙度、金属度）句柄
			std::unordered_map<int, std::pair<uint64_t, uint64_t>> split_handles;

			//读取图像像素（内嵌字节优先，外部 uri 回退）
			bool image_pixels_load(int image_index, vector<uint8_t>& pixels, uint32_t& width, uint32_t& height)
			{
				width = 0;
				height = 0;
				if (image_index < 0 || static_cast<size_t>(image_index) >= asset->images.size())
					return false;
				const Gltf_Image& image = asset->images[static_cast<size_t>(image_index)];
				Texture_Image_Info info;
				std::string error;
				//内嵌图像
				if (!image.embedded_bytes.empty())
				{
					if (!texture_image_load_memory(image.embedded_bytes.data(), image.embedded_bytes.size(),
						pixels, info, &error, 0))
					{
						logger.warn("渲染glTF:: 内嵌图像解码失败（{}：{}）", image.name, error);
						return false;
					}
					width = info.width;
					height = info.height;
					return true;
				}
				//外部 uri
				if (!image.uri.empty())
				{
					const string path = gltf_path_join(base_dir, gltf_uri_normalize(image.uri));
					if (texture_image_load(path, pixels, info, &error, 0))
					{
						width = info.width;
						height = info.height;
						return true;
					}
					logger.warn("渲染glTF:: 外部图像加载失败（{}：{}）", image.uri, error);
				}
				return false;
			}

			//按图像下标取纹理句柄（同图像复用）
			uint64_t texture_from_image(int image_index)
			{
				if (image_index < 0 || static_cast<size_t>(image_index) >= asset->images.size())
					return 0;
				auto found = image_handles.find(image_index);
				if (found != image_handles.end())
					return found->second;
				vector<uint8_t> pixels;
				uint32_t width = 0;
				uint32_t height = 0;
				uint64_t handle = 0;
				if (image_pixels_load(image_index, pixels, width, height)
					&& renderer->resource().texture_load(handle, pixels.data(), width, height))
					created.push_back(handle);
				else
					handle = 0;
				image_handles.emplace(image_index, handle);
				return handle;
			}

			//按纹理下标取纹理句柄
			uint64_t texture_from_texture(int texture_index)
			{
				if (texture_index < 0 || static_cast<size_t>(texture_index) >= asset->textures.size())
					return 0;
				return texture_from_image(asset->textures[static_cast<size_t>(texture_index)].source);
			}

			//拆分金属度粗糙度贴图（glTF：G = 粗糙度、B = 金属度；引擎材质分别读 R 通道）
			void split_metallic_roughness(int texture_index, uint64_t& roughness_out, uint64_t& metallic_out)
			{
				roughness_out = 0;
				metallic_out = 0;
				if (texture_index < 0 || static_cast<size_t>(texture_index) >= asset->textures.size())
					return;
				auto found = split_handles.find(texture_index);
				if (found != split_handles.end())
				{
					roughness_out = found->second.first;
					metallic_out = found->second.second;
					return;
				}
				const int image_index = asset->textures[static_cast<size_t>(texture_index)].source;
				vector<uint8_t> pixels;
				uint32_t width = 0;
				uint32_t height = 0;
				if (!image_pixels_load(image_index, pixels, width, height) || width == 0 || height == 0)
				{
					split_handles.emplace(texture_index, std::make_pair(0ull, 0ull));
					return;
				}
				const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
				if (pixels.size() < pixel_count * 4u)
				{
					split_handles.emplace(texture_index, std::make_pair(0ull, 0ull));
					return;
				}
				//拆成两张灰度 RGBA
				vector<uint8_t> roughness_pixels(pixel_count * 4u, 255);
				vector<uint8_t> metallic_pixels(pixel_count * 4u, 255);
				for (size_t pixel = 0; pixel < pixel_count; ++pixel)
				{
					const uint8_t roughness = pixels[pixel * 4u + 1u];
					const uint8_t metallic = pixels[pixel * 4u + 2u];
					roughness_pixels[pixel * 4u + 0u] = roughness;
					roughness_pixels[pixel * 4u + 1u] = roughness;
					roughness_pixels[pixel * 4u + 2u] = roughness;
					metallic_pixels[pixel * 4u + 0u] = metallic;
					metallic_pixels[pixel * 4u + 1u] = metallic;
					metallic_pixels[pixel * 4u + 2u] = metallic;
				}
				uint64_t rough_handle = 0;
				uint64_t metal_handle = 0;
				if (renderer->resource().texture_load(rough_handle, roughness_pixels.data(), width, height))
				{
					created.push_back(rough_handle);
					roughness_out = rough_handle;
				}
				if (renderer->resource().texture_load(metal_handle, metallic_pixels.data(), width, height))
				{
					created.push_back(metal_handle);
					metallic_out = metal_handle;
				}
				split_handles.emplace(texture_index, std::make_pair(roughness_out, metallic_out));
			}
		};
	}

	//追加形态目标到合并集合（同名目标合并增量；顶点下标按图元基准偏移；2026-12-18）
	void gltf_morph_append(Morph_Set& morph_set, uint32_t base_vertex, const vector<Morph_Target>& targets)
	{
		for (const Morph_Target& target : targets)
		{
			const string name = target.name.empty()
				? std::format("morph_{}", morph_set.targets.size()) : target.name;
			Morph_Target* existing = nullptr;
			for (Morph_Target& candidate : morph_set.targets)
				if (candidate.name == name)
				{
					existing = &candidate;
					break;
				}
			if (existing == nullptr)
			{
				Morph_Target copy;
				copy.name = name;
				copy.default_weight = target.default_weight;
				morph_set.targets.push_back(std::move(copy));
				existing = &morph_set.targets.back();
			}
			for (const Morph_Delta& delta : target.deltas)
			{
				Morph_Delta shifted = delta;
				shifted.vertex_index += base_vertex;
				existing->deltas.push_back(shifted);
			}
		}
	}

	//网格构建（节点世界变换烘焙 / 蒙皮 / 形态目标 ＋ 多图元分段合并）
	bool gltf_mesh_build(Renderer& renderer, const Gltf_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		//判断是否存在蒙皮节点图元
		bool any_skinned = false;
		for (const Gltf_Node& node : asset.nodes)
		{
			if (node.mesh < 0 || static_cast<size_t>(node.mesh) >= asset.meshes.size()
				|| node.skin < 0 || static_cast<size_t>(node.skin) >= asset.skins.size())
				continue;
			for (const Gltf_Primitive& primitive : asset.meshes[static_cast<size_t>(node.mesh)].primitives)
				if (!primitive.skin_joints.empty() && !primitive.skin_weights.empty())
					any_skinned = true;
		}

		//蒙皮路径（2026-12-18）
		if (any_skinned)
		{
			Skinned_Mesh_Data merged;
			vector<Mesh_Section> sections;
			Morph_Set morph_set;
			uint32_t bone_count = 0;
			for (const Gltf_Node& node : asset.nodes)
			{
				if (node.mesh < 0 || static_cast<size_t>(node.mesh) >= asset.meshes.size()
					|| node.skin < 0 || static_cast<size_t>(node.skin) >= asset.skins.size())
					continue;
				const Gltf_Skin& skin = asset.skins[static_cast<size_t>(node.skin)];
				const Gltf_Mesh& mesh = asset.meshes[static_cast<size_t>(node.mesh)];
				for (const Gltf_Primitive& primitive : mesh.primitives)
				{
					if (primitive.data.vertices.empty() || primitive.data.indices.empty())
						continue;
					const size_t vertex_count = primitive.data.vertices.size();
					if (primitive.skin_joints.size() != vertex_count * 4u
						|| primitive.skin_weights.size() != vertex_count * 4u)
						continue;
					const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
					const uint32_t first_index = static_cast<uint32_t>(merged.indices.size());
					for (size_t vertex_index = 0; vertex_index < vertex_count; ++vertex_index)
					{
						const Vertex& source = primitive.data.vertices[vertex_index];
						Skinned_Vertex vertex{};
						for (int component = 0; component < 3; ++component)
						{
							vertex.position[component] = source.position[component];
							vertex.normal[component] = source.normal[component];
						}
						vertex.uv[0] = source.uv[0];
						vertex.uv[1] = source.uv[1];
						//权重归一化到 65535
						float weights[4] = {};
						float total = 0.0f;
						for (int component = 0; component < 4; ++component)
						{
							float weight = primitive.skin_weights[vertex_index * 4u + static_cast<size_t>(component)];
							if (!std::isfinite(weight) || weight < 0.0f)
								weight = 0.0f;
							weights[component] = weight;
							total += weight;
						}
						if (total <= 0.0f)
						{
							vertex.joint[0] = 0;
							vertex.weight[0] = 65535;
						}
						else
						{
							uint32_t accumulated = 0;
							for (int component = 0; component < 4; ++component)
							{
								const uint32_t joint = primitive.skin_joints[vertex_index * 4u + static_cast<size_t>(component)];
								//关节下标越界拒绝
								if (joint >= skin.joints.size())
								{
									logger.warn("渲染glTF:: 蒙皮关节下标 {} 越界（关节数 {}）", joint, skin.joints.size());
									return false;
								}
								vertex.joint[component] = static_cast<uint16_t>(joint);
								const uint16_t encoded = static_cast<uint16_t>(
									std::min(65535.0f, weights[component] / total * 65535.0f + 0.5f));
								vertex.weight[component] = encoded;
								accumulated += encoded;
							}
							if (accumulated != 65535)
							{
								int32_t adjusted = static_cast<int32_t>(vertex.weight[0])
									+ (65535 - static_cast<int32_t>(accumulated));
								if (adjusted < 0)
									adjusted = 0;
								if (adjusted > 65535)
									adjusted = 65535;
								vertex.weight[0] = static_cast<uint16_t>(adjusted);
							}
						}
						merged.vertices.push_back(vertex);
					}
					for (uint32_t index : primitive.data.indices)
						merged.indices.push_back(base_vertex + index);
					Mesh_Section section;
					section.first_index = first_index;
					section.index_count = static_cast<uint32_t>(primitive.data.indices.size());
					section.material = primitive.material >= 0 ? static_cast<uint32_t>(primitive.material) : 0u;
					sections.push_back(section);
					gltf_morph_append(morph_set, base_vertex, primitive.morph_targets);
					if (skin.joints.size() > bone_count)
						bone_count = static_cast<uint32_t>(skin.joints.size());
				}
			}
			if (sections.empty() || merged.vertices.empty() || merged.indices.empty())
			{
				logger.warn("渲染glTF:: 资产不含可用蒙皮网格图元");
				return false;
			}
			Mesh_Handle handle = 0;
			bool loaded = false;
			if (!morph_set.targets.empty())
				loaded = renderer.resource().mesh_load_skinned_morph(handle, merged, morph_set,
					sections.data(), static_cast<uint32_t>(sections.size()), bone_count);
			else
				loaded = renderer.resource().mesh_load_skinned_sections(handle, merged,
					sections.data(), static_cast<uint32_t>(sections.size()), bone_count);
			if (!loaded)
				return false;
			mesh_out = handle;
			if (skinned_out != nullptr)
				*skinned_out = true;
			if (bone_count_out != nullptr)
				*bone_count_out = bone_count;
			return true;
		}

		//静态路径（节点世界变换烘焙 ＋ 多图元分段 ＋ 形态目标）
		Mesh_Data merged;
		vector<Mesh_Section> sections;
		Morph_Set morph_set;
		//节点世界矩阵缓存（0 未访问 / 1 访问中 / 2 完成）
		vector<float> world_cache(asset.nodes.size() * 16u, 0.0f);
		vector<uint8_t> node_state(asset.nodes.size(), 0);
		for (size_t node_index = 0; node_index < asset.nodes.size(); ++node_index)
		{
			const Gltf_Node& node = asset.nodes[node_index];
			if (node.mesh < 0 || static_cast<size_t>(node.mesh) >= asset.meshes.size())
				continue;
			float world[16] = {};
			if (!gltf_node_world_get(asset, static_cast<int>(node_index), world_cache, node_state, world))
			{
				logger.warn("渲染glTF:: 节点层级非法（环或父下标越界），网格构建拒绝");
				return false;
			}
			const Gltf_Mesh& mesh = asset.meshes[static_cast<size_t>(node.mesh)];
			for (const Gltf_Primitive& primitive : mesh.primitives)
			{
				if (primitive.data.vertices.empty() || primitive.data.indices.empty())
					continue;
				const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
				gltf_primitive_append(primitive, world, merged, sections);
				gltf_morph_append(morph_set, base_vertex, primitive.morph_targets);
			}
		}
		//无节点引用网格时按网格直接装配（单位变换）
		if (sections.empty())
		{
			float identity[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
				0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
			for (const Gltf_Mesh& mesh : asset.meshes)
				for (const Gltf_Primitive& primitive : mesh.primitives)
				{
					if (primitive.data.vertices.empty() || primitive.data.indices.empty())
						continue;
					const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
					gltf_primitive_append(primitive, identity, merged, sections);
					gltf_morph_append(morph_set, base_vertex, primitive.morph_targets);
				}
		}
		if (sections.empty() || merged.vertices.empty() || merged.indices.empty())
		{
			logger.warn("渲染glTF:: 资产不含可用静态网格图元");
			return false;
		}
		Mesh_Handle handle = 0;
		bool loaded = false;
		if (!morph_set.targets.empty())
			loaded = renderer.resource().mesh_load_morph(handle, merged, morph_set,
				sections.data(), static_cast<uint32_t>(sections.size()));
		else
			loaded = renderer.resource().mesh_load_sections(handle, merged, sections.data(),
				static_cast<uint32_t>(sections.size()));
		if (!loaded)
			return false;
		mesh_out = handle;
		return true;
	}

	//从 glTF / GLB 文件创建网格
	bool gltf_mesh_load(Renderer& renderer, const string& path, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
			return false;
		return gltf_mesh_build(renderer, asset, mesh_out, skinned_out, bone_count_out);
	}

	//骨架构建（Gltf_Asset 指定蒙皮 → Skeleton_Asset）
	bool gltf_skeleton_build(const Gltf_Asset& asset, int skin_index, Skeleton_Asset& receiver)
	{
		if (!gltf_skeleton_asset_build(asset, skin_index, receiver))
			return false;
		if (receiver.bone_count() > ANIMATION_ACTOR_BONES_MAX)
		{
			logger.warn("渲染glTF:: 骨架骨骼数 {} 超出单演员上限 {}", receiver.bone_count(),
				ANIMATION_ACTOR_BONES_MAX);
			receiver = Skeleton_Asset{};
			return false;
		}
		return true;
	}

	//从 glTF / GLB 文件构建骨架
	bool gltf_skeleton_load(const string& path, int skin_index, Skeleton_Asset& receiver)
	{
		receiver = Skeleton_Asset{};
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
			return false;
		return gltf_skeleton_build(asset, skin_index, receiver);
	}

	//动画片段构建（Gltf_Asset → Animation_Clip）
	bool gltf_animation_build(const Gltf_Asset& asset, uint32_t animation_index, Animation_Clip& receiver)
	{
		receiver = Animation_Clip{};
		if (animation_index >= asset.animations.size())
			return false;
		const Gltf_Animation& source = asset.animations[animation_index];
		Animation_Clip clip;
		clip.name = source.name;
		float duration = 0.0f;
		for (const Gltf_Animation_Channel& channel : source.channels)
		{
			if (channel.node < 0 || static_cast<size_t>(channel.node) >= asset.nodes.size())
				continue;
			const Gltf_Node& node = asset.nodes[static_cast<size_t>(channel.node)];
			const string bone_name = node.name.empty()
				? std::format("node_{}", channel.node) : node.name;
			if (channel.times.empty() || channel.times.size() * channel.value_stride != channel.values.size())
				continue;
			//形态权重通道：按目标索引拆分多条 Morph 轨道
			if (channel.path == Gltf_Animation_Path::Weights)
			{
				for (uint32_t target = 0; target < channel.value_stride; ++target)
				{
					Animation_Track track;
					track.bone = std::format("{}/morph_{}", bone_name, target);
					track.channel = Animation_Channel::Morph;
					track.interpolation = Animation_Interpolation::Linear;
					for (size_t key = 0; key < channel.times.size(); ++key)
					{
						Animation_Key animation_key;
						animation_key.time = channel.times[key];
						animation_key.value[0] = channel.values[key * channel.value_stride + target];
						track.keys.push_back(animation_key);
						if (animation_key.time > duration)
							duration = animation_key.time;
					}
					if (!track.keys.empty())
						clip.tracks.push_back(std::move(track));
				}
				continue;
			}
			Animation_Track track;
			track.bone = bone_name;
			if (channel.path == Gltf_Animation_Path::Rotation)
				track.channel = Animation_Channel::Rotation;
			else if (channel.path == Gltf_Animation_Path::Scale)
				track.channel = Animation_Channel::Scale;
			else
				track.channel = Animation_Channel::Translation;
			track.interpolation = Animation_Interpolation::Linear;
			for (size_t key = 0; key < channel.times.size(); ++key)
			{
				Animation_Key animation_key;
				animation_key.time = channel.times[key];
				for (size_t component = 0; component < 4; ++component)
					animation_key.value[component] = channel.values[key * channel.value_stride + component];
				track.keys.push_back(animation_key);
				if (animation_key.time > duration)
					duration = animation_key.time;
			}
			if (!track.keys.empty())
				clip.tracks.push_back(std::move(track));
		}
		if (clip.tracks.empty())
			return false;
		clip.duration = duration;
		if (!animation_clip_valid(clip))
			return false;
		receiver = std::move(clip);
		return true;
	}

	//从 glTF / GLB 文件加载动画片段
	bool gltf_animation_load(const string& path, uint32_t animation_index,
		std::shared_ptr<const Animation_Clip>& clip_out)
	{
		clip_out.reset();
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
			return false;
		Animation_Clip clip;
		if (!gltf_animation_build(asset, animation_index, clip))
			return false;
		clip_out = std::make_shared<const Animation_Clip>(std::move(clip));
		return true;
	}

	//读取动画名称清单
	bool gltf_animation_names(const Gltf_Asset& asset, vector<string>& names_out)
	{
		names_out.clear();
		for (const Gltf_Animation& animation : asset.animations)
			names_out.push_back(animation.name);
		return !names_out.empty();
	}

	//从 glTF / GLB 文件读取动画名称清单
	bool gltf_animation_names_load(const string& path, vector<string>& names_out)
	{
		names_out.clear();
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
			return false;
		return gltf_animation_names(asset, names_out);
	}

	//材质构建（由已解析的 Gltf_Asset 创建材质与贴图）
	bool gltf_material_build(Renderer& renderer, const Gltf_Asset& asset, const string& base_dir,
		vector<Material_Handle>& materials_out, vector<string>* names_out, vector<uint64_t>* textures_out)
	{
		materials_out.clear();
		if (names_out != nullptr)
			names_out->clear();
		if (textures_out != nullptr)
			textures_out->clear();
		//无材质视为合法（由调用方使用默认材质）
		if (asset.materials.empty())
			return true;

		Gltf_Texture_Loader loader;
		loader.renderer = &renderer;
		loader.asset = &asset;
		loader.base_dir = base_dir;
		vector<Material_Handle> created_materials;

		for (size_t index = 0; index < asset.materials.size(); ++index)
		{
			const Gltf_Material& source = asset.materials[index];
			Material_Data data;
			//基础颜色与基础色贴图
			data.texture = loader.texture_from_texture(source.base_color_texture);
			data.tint_override = true;
			for (size_t component = 0; component < 4; ++component)
				data.tint[component] = gltf_clamp_unit(source.base_color[component]);
			//PBR 标量（粗糙度下限 0.06）
			float roughness = std::isfinite(source.roughness) ? source.roughness : 1.0f;
			if (roughness < 0.06f)
				roughness = 0.06f;
			if (roughness > 4.0f)
				roughness = 4.0f;
			data.pbr_override = true;
			data.pbr_roughness = roughness;
			data.pbr_metallic = gltf_clamp_unit(source.metallic);
			//自发光
			const uint64_t emissive_texture = loader.texture_from_texture(source.emissive_texture);
			float emissive_luminance = 0.2126f * source.emissive[0] + 0.7152f * source.emissive[1]
				+ 0.0722f * source.emissive[2];
			emissive_luminance = gltf_clamp_unit(emissive_luminance);
			if (emissive_texture != 0 && emissive_luminance <= 0.0f)
				emissive_luminance = 1.0f;
			data.emissive = emissive_luminance;
			data.emissive_texture = emissive_texture;
			//法线贴图与强度
			data.normal_texture = loader.texture_from_texture(source.normal_texture);
			if (data.normal_texture != 0)
			{
				float normal_scale = std::isfinite(source.normal_scale) ? source.normal_scale : 1.0f;
				if (normal_scale <= 0.0f)
					normal_scale = 1.0f;
				if (normal_scale > 4.0f)
					normal_scale = 4.0f;
				data.normal_strength = normal_scale;
			}
			//金属度粗糙度贴图（分通道拆分）
			loader.split_metallic_roughness(source.metallic_roughness_texture,
				data.roughness_texture, data.metallic_texture);
			//遮蔽贴图
			data.ao_texture = loader.texture_from_texture(source.occlusion_texture);
			//透明模式与双面
			if (source.alpha_mode == 2)
				data.blend = Blend_Mode::Alpha;
			else if (source.alpha_mode == 1)
			{
				const float cutoff = std::isfinite(source.alpha_cutoff) ? source.alpha_cutoff : 0.5f;
				data.alpha_cutoff = gltf_clamp_unit(cutoff);
			}
			data.double_sided = source.double_sided;
			//创建材质
			Material_Handle handle = 0;
			if (!renderer.resource().material_load(handle, data))
			{
				logger.warn("渲染glTF:: 材质 {} 创建失败，回退本次已建资源", source.name);
				for (Material_Handle created : created_materials)
					renderer.resource().material_unload(created);
				for (uint64_t texture : loader.created)
					renderer.resource().texture_unload(texture);
				return false;
			}
			created_materials.push_back(handle);
			materials_out.push_back(handle);
			if (names_out != nullptr)
				names_out->push_back(source.name.empty() ? std::format("material_{}", index) : source.name);
		}
		if (textures_out != nullptr)
			*textures_out = std::move(loader.created);
		return true;
	}

	//从 glTF / GLB 文件创建材质
	bool gltf_material_load(Renderer& renderer, const string& path,
		vector<Material_Handle>& materials_out, vector<string>* names_out, vector<uint64_t>* textures_out)
	{
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
		{
			materials_out.clear();
			if (names_out != nullptr)
				names_out->clear();
			if (textures_out != nullptr)
				textures_out->clear();
			return false;
		}
		return gltf_material_build(renderer, asset, gltf_directory_of(path), materials_out, names_out, textures_out);
	}
}
