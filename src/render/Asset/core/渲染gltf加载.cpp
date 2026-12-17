//获取 glTF 渲染加载声明
#include "src/render/Asset/渲染gltf加载.h"
//获取模块局部命名空间使用
#include "src/render/Asset/局部命名空间使用.h"
//获取图像加载器（内嵌图像内存解码 / 外部图像解码）
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"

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

	//网格构建（节点世界变换烘焙 ＋ 多图元分段合并）
	bool gltf_mesh_build(Renderer& renderer, const Gltf_Asset& asset, Mesh_Handle& mesh_out)
	{
		mesh_out = 0;
		Mesh_Data merged;
		vector<Mesh_Section> sections;
		//节点世界矩阵缓存（0 未访问 / 1 访问中 / 2 完成）
		vector<float> world_cache(asset.nodes.size() * 16u, 0.0f);
		vector<uint8_t> node_state(asset.nodes.size(), 0);
		//逐节点烘焙世界变换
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
				gltf_primitive_append(primitive, world, merged, sections);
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
					gltf_primitive_append(primitive, identity, merged, sections);
				}
		}
		if (sections.empty() || merged.vertices.empty() || merged.indices.empty())
		{
			logger.warn("渲染glTF:: 资产不含可用静态网格图元");
			return false;
		}
		Mesh_Handle handle = 0;
		if (!renderer.resource().mesh_load_sections(handle, merged, sections.data(),
			static_cast<uint32_t>(sections.size())))
			return false;
		mesh_out = handle;
		return true;
	}

	//从 glTF / GLB 文件创建网格
	bool gltf_mesh_load(Renderer& renderer, const string& path, Mesh_Handle& mesh_out)
	{
		Gltf_Asset asset;
		if (!Gltf_Loader::load_file(path, asset))
		{
			mesh_out = 0;
			return false;
		}
		return gltf_mesh_build(renderer, asset, mesh_out);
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
