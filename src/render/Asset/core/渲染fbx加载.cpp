//获取 FBX 渲染加载声明
#include "src/render/Asset/渲染fbx加载.h"
//获取模块局部命名空间使用
#include "src/render/Asset/局部命名空间使用.h"
//获取图像加载器（内嵌贴图内存解码）
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"
//获取系统层 FBX 骨架转换
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/fbx骨架转换.h"
//获取单演员骨骼数上限
#include "src/render/Animation/动画数据.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace
	{
		//取文件所在目录（保留末尾分隔符；无目录返回空串）
		string fbx_directory_of(const string& path)
		{
			const size_t cut = path.find_last_of("/\\");
			if (cut == string::npos)
				return string();
			return path.substr(0, cut + 1);
		}

		//相对路径归一化（反斜杠转正斜杠并去掉前导 "./"）
		string fbx_relative_normalize(const string& relative)
		{
			string path = relative;
			for (char& ch : path)
				if (ch == '\\')
					ch = '/';
			while (path.rfind("./", 0) == 0)
				path = path.substr(2);
			return path;
		}

		//相对路径拼接到基准目录（绝对路径原样返回）
		string fbx_path_join(const string& base_dir, const string& relative)
		{
			if (relative.empty())
				return string();
			//盘符绝对路径
			if (relative.size() >= 2 && relative[1] == ':')
				return relative;
			//根斜杠绝对路径
			if (relative[0] == '/' || relative[0] == '\\')
				return relative;
			return base_dir + relative;
		}

		//加载单张 FBX 贴图（内嵌字节优先，外部相对路径回退；失败返回 0）
		uint64_t fbx_texture_load(Renderer& renderer, const Fbx_Texture& texture, const string& base_dir)
		{
			//内嵌图像解码并上传
			if (!texture.embedded_bytes.empty())
			{
				vector<uint8_t> pixels;
				Texture_Image_Info info;
				std::string error;
				if (texture_image_load_memory(texture.embedded_bytes.data(), texture.embedded_bytes.size(),
					pixels, info, &error))
				{
					uint64_t handle = 0;
					if (renderer.resource().texture_load(handle, pixels.data(), info.width, info.height))
						return handle;
					logger.warn("渲染FBX:: 内嵌贴图上传失败（{}）", texture.name);
				}
				else
					logger.warn("渲染FBX:: 内嵌贴图解码失败（{}：{}）", texture.name, error);
			}
			//外部相对路径（依次尝试基准目录拼接、仅文件名、原相对路径）
			if (!texture.relative_path.empty())
			{
				const string relative = fbx_relative_normalize(texture.relative_path);
				vector<string> candidates;
				candidates.push_back(fbx_path_join(base_dir, relative));
				const size_t cut = relative.find_last_of('/');
				if (cut != string::npos)
				{
					const string filename = relative.substr(cut + 1);
					candidates.push_back(fbx_path_join(base_dir, filename));
					candidates.push_back(filename);
				}
				else
					candidates.push_back(relative);
				for (const string& candidate : candidates)
				{
					uint64_t handle = 0;
					if (renderer.resource().texture_load_file(handle, candidate))
						return handle;
				}
				logger.warn("渲染FBX:: 外部贴图加载失败（{}）", texture.relative_path);
			}
			return 0;
		}

		//数值夹到 [0, 1]
		float fbx_clamp_unit(float value)
		{
			if (!std::isfinite(value))
				return 0.0f;
			if (value < 0.0f)
				return 0.0f;
			if (value > 1.0f)
				return 1.0f;
			return value;
		}
	}

	//网格构建（由已解析的 Fbx_Asset 创建网格资源）
	bool fbx_mesh_build(Renderer& renderer, const Fbx_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		//默认无结果
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		//是否含蒙皮图元
		bool any_skinned = false;
		bool any_primitive = false;
		for (const Fbx_Mesh& mesh : asset.meshes)
		{
			for (const Fbx_Primitive& primitive : mesh.primitives)
			{
				if (primitive.data.vertices.empty() || primitive.data.indices.empty())
					continue;
				any_primitive = true;
				if (!primitive.skinned_vertices.empty()
					&& primitive.skinned_vertices.size() == primitive.data.vertices.size()
					&& primitive.bone_count > 0)
					any_skinned = true;
			}
		}
		if (!any_primitive)
		{
			logger.warn("渲染FBX:: 资产不含可用网格图元");
			return false;
		}

		//合并各网格形态目标（顶点下标按网格基准偏移）
		Morph_Set morph_set;
		auto collect_morphs = [&](uint32_t base_vertex, const vector<Morph_Target>& targets)
		{
			for (const Morph_Target& target : targets)
			{
				Morph_Target copy = target;
				if (copy.name.empty())
					copy.name = std::format("morph_{}", morph_set.targets.size());
				//重名追加序号
				bool duplicate = false;
				for (const Morph_Target& existing : morph_set.targets)
					if (existing.name == copy.name)
						duplicate = true;
				if (duplicate)
					copy.name = std::format("{}_{}", copy.name, morph_set.targets.size());
				for (Morph_Delta& delta : copy.deltas)
					delta.vertex_index += base_vertex;
				morph_set.targets.push_back(std::move(copy));
			}
		};

		//蒙皮路径（混合文件只取蒙皮图元）
		if (any_skinned)
		{
			Skinned_Mesh_Data merged;
			vector<Mesh_Section> sections;
			uint32_t bone_count = 0;
			for (const Fbx_Mesh& mesh : asset.meshes)
			{
				const uint32_t mesh_base = static_cast<uint32_t>(merged.vertices.size());
				for (const Fbx_Primitive& primitive : mesh.primitives)
				{
					if (primitive.skinned_vertices.empty() || primitive.bone_count == 0
						|| primitive.skinned_vertices.size() != primitive.data.vertices.size())
						continue;
					const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
					const uint32_t first_index = static_cast<uint32_t>(merged.indices.size());
					merged.vertices.insert(merged.vertices.end(), primitive.skinned_vertices.begin(),
						primitive.skinned_vertices.end());
					for (uint32_t index : primitive.data.indices)
						merged.indices.push_back(base_vertex + index);
					Mesh_Section section;
					section.first_index = first_index;
					section.index_count = static_cast<uint32_t>(primitive.data.indices.size());
					section.material = primitive.material >= 0 ? static_cast<uint32_t>(primitive.material) : 0u;
					sections.push_back(section);
					if (primitive.bone_count > bone_count)
						bone_count = primitive.bone_count;
				}
				collect_morphs(mesh_base, mesh.morph_targets);
			}
			if (merged.vertices.empty() || merged.indices.empty())
			{
				logger.warn("渲染FBX:: 蒙皮图元为空");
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

		//静态路径（图元合并为分段网格）
		Mesh_Data merged;
		vector<Mesh_Section> sections;
		for (const Fbx_Mesh& mesh : asset.meshes)
		{
			const uint32_t mesh_base = static_cast<uint32_t>(merged.vertices.size());
			for (const Fbx_Primitive& primitive : mesh.primitives)
			{
				if (primitive.data.vertices.empty() || primitive.data.indices.empty())
					continue;
				const uint32_t base_vertex = static_cast<uint32_t>(merged.vertices.size());
				const uint32_t first_index = static_cast<uint32_t>(merged.indices.size());
				merged.vertices.insert(merged.vertices.end(), primitive.data.vertices.begin(),
					primitive.data.vertices.end());
				for (uint32_t index : primitive.data.indices)
					merged.indices.push_back(base_vertex + index);
				Mesh_Section section;
				section.first_index = first_index;
				section.index_count = static_cast<uint32_t>(primitive.data.indices.size());
				section.material = primitive.material >= 0 ? static_cast<uint32_t>(primitive.material) : 0u;
				sections.push_back(section);
			}
			collect_morphs(mesh_base, mesh.morph_targets);
		}
		if (merged.vertices.empty() || merged.indices.empty())
			return false;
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

	//从 FBX 文件创建网格
	bool fbx_mesh_load(Renderer& renderer, const string& path, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		//默认无结果
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		Fbx_Load_Options options;
		options.load_animation = false;
		Fbx_Asset asset;
		if (!Fbx_Loader::load_file(path, asset, options))
			return false;
		return fbx_mesh_build(renderer, asset, mesh_out, skinned_out, bone_count_out);
	}

	//材质构建（由已解析的 Fbx_Asset 创建材质与贴图）
	bool fbx_material_build(Renderer& renderer, const Fbx_Asset& asset, const string& base_dir,
		vector<Material_Handle>& materials_out, vector<string>* names_out, vector<uint64_t>* textures_out)
	{
		//清空输出
		materials_out.clear();
		if (names_out != nullptr)
			names_out->clear();
		if (textures_out != nullptr)
			textures_out->clear();
		//无材质视为合法（由调用方使用默认材质）
		if (asset.materials.empty())
			return true;

		//本次已建资源（失败时整体回退）
		vector<Material_Handle> created_materials;
		vector<uint64_t> created_textures;
		//贴图缓存（下标 → 句柄；0 表示加载失败）
		std::unordered_map<int, uint64_t> texture_cache;
		auto resolve_texture = [&](int texture_index) -> uint64_t
		{
			if (texture_index < 0 || static_cast<size_t>(texture_index) >= asset.textures.size())
				return 0;
			auto cached = texture_cache.find(texture_index);
			if (cached != texture_cache.end())
				return cached->second;
			const uint64_t handle = fbx_texture_load(renderer, asset.textures[static_cast<size_t>(texture_index)], base_dir);
			texture_cache.emplace(texture_index, handle);
			if (handle != 0)
				created_textures.push_back(handle);
			return handle;
		};

		for (size_t index = 0; index < asset.materials.size(); ++index)
		{
			const Fbx_Material& source = asset.materials[index];
			Material_Data data;
			//基础色贴图与反照率色调（有贴图时用白色避免默认漫反射灰压暗贴图，仅取 alpha）
			const uint64_t base_texture = resolve_texture(source.base_color_texture);
			data.texture = base_texture;
			data.tint_override = true;
			if (base_texture != 0)
			{
				data.tint[0] = 1.0f;
				data.tint[1] = 1.0f;
				data.tint[2] = 1.0f;
				data.tint[3] = fbx_clamp_unit(source.base_color[3]);
			}
			else
			{
				for (size_t component = 0; component < 4; ++component)
					data.tint[component] = fbx_clamp_unit(source.base_color[component]);
			}
			//PBR 标量（粗糙度下限 0.06 避开材质层合法域下界 0.05）
			float roughness = std::isfinite(source.roughness) ? source.roughness : 1.0f;
			if (roughness < 0.06f)
				roughness = 0.06f;
			if (roughness > 4.0f)
				roughness = 4.0f;
			data.pbr_override = true;
			data.pbr_roughness = roughness;
			data.pbr_metallic = fbx_clamp_unit(source.metallic);
			//自发光（颜色亮度；有贴图但颜色为零时按满强度）
			const uint64_t emissive_texture = resolve_texture(source.emissive_texture);
			float emissive_luminance = 0.2126f * source.emissive[0] + 0.7152f * source.emissive[1]
				+ 0.0722f * source.emissive[2];
			emissive_luminance = fbx_clamp_unit(emissive_luminance);
			if (emissive_texture != 0 && emissive_luminance <= 0.0f)
				emissive_luminance = 1.0f;
			data.emissive = emissive_luminance;
			data.emissive_texture = emissive_texture;
			//法线 / 粗糙度 / 金属度 / 遮蔽贴图
			data.normal_texture = resolve_texture(source.normal_texture);
			if (data.normal_texture != 0)
				data.normal_strength = 1.0f;
			data.roughness_texture = resolve_texture(source.roughness_texture);
			data.metallic_texture = resolve_texture(source.metallic_texture);
			data.ao_texture = resolve_texture(source.occlusion_texture);
			//透明模式与双面
			if (source.alpha_mode == 2)
				data.blend = Blend_Mode::Alpha;
			else if (source.alpha_mode == 1)
				data.alpha_cutoff = 0.5f;
			data.double_sided = source.double_sided;
			//创建材质
			Material_Handle handle = 0;
			if (!renderer.resource().material_load(handle, data))
			{
				logger.warn("渲染FBX:: 材质 {} 创建失败，回退本次已建资源", source.name);
				for (Material_Handle created : created_materials)
					renderer.resource().material_unload(created);
				for (uint64_t texture : created_textures)
					renderer.resource().texture_unload(texture);
				return false;
			}
			created_materials.push_back(handle);
			materials_out.push_back(handle);
			if (names_out != nullptr)
				names_out->push_back(source.name.empty() ? std::format("material_{}", index) : source.name);
		}
		if (textures_out != nullptr)
			*textures_out = std::move(created_textures);
		return true;
	}

	//从 FBX 文件创建材质
	bool fbx_material_load(Renderer& renderer, const string& path,
		vector<Material_Handle>& materials_out, vector<string>* names_out, vector<uint64_t>* textures_out)
	{
		Fbx_Load_Options options;
		options.load_skeleton = false;
		options.load_animation = false;
		Fbx_Asset asset;
		if (!Fbx_Loader::load_file(path, asset, options))
		{
			materials_out.clear();
			if (names_out != nullptr)
				names_out->clear();
			if (textures_out != nullptr)
				textures_out->clear();
			return false;
		}
		return fbx_material_build(renderer, asset, fbx_directory_of(path), materials_out, names_out, textures_out);
	}

	//骨架构建（Fbx_Asset → Skeleton_Asset）
	bool fbx_skeleton_build(const Fbx_Asset& asset, Skeleton_Asset& receiver)
	{
		//经系统层转换入口
		if (!fbx_skeleton_asset_build(asset, receiver))
			return false;
		//骨骼数须在单演员上限内
		if (receiver.bone_count() > ANIMATION_ACTOR_BONES_MAX)
		{
			logger.warn("渲染FBX:: 骨架骨骼数 {} 超出单演员上限 {}", receiver.bone_count(),
				ANIMATION_ACTOR_BONES_MAX);
			receiver = Skeleton_Asset{};
			return false;
		}
		return true;
	}

	//从 FBX 文件构建骨架
	bool fbx_skeleton_load(const string& path, Skeleton_Asset& receiver)
	{
		receiver = Skeleton_Asset{};
		Fbx_Load_Options options;
		options.load_animation = false;
		Fbx_Asset asset;
		if (!Fbx_Loader::load_file(path, asset, options))
			return false;
		return fbx_skeleton_build(asset, receiver);
	}

	//动画片段构建（Fbx_Asset → Animation_Clip）
	bool fbx_animation_build(const Fbx_Asset& asset, uint32_t clip_index, Animation_Clip& receiver)
	{
		//先清空输出
		receiver = Animation_Clip{};
		//下标越界
		if (clip_index >= asset.animations.size())
			return false;
		const Fbx_Animation& source = asset.animations[clip_index];
		Animation_Clip clip;
		clip.name = source.name;
		clip.duration = source.duration;
		//逐轨道转换
		for (const Fbx_Animation_Track& source_track : source.tracks)
		{
			if (source_track.bone.empty() || source_track.keys.empty())
				continue;
			Animation_Track track;
			track.bone = source_track.bone;
			//通道映射
			switch (source_track.channel)
			{
			case Fbx_Channel::Translation:
				track.channel = Animation_Channel::Translation;
				break;
			case Fbx_Channel::Rotation:
				track.channel = Animation_Channel::Rotation;
				break;
			case Fbx_Channel::Scale:
				track.channel = Animation_Channel::Scale;
				break;
			case Fbx_Channel::Morph:
				track.channel = Animation_Channel::Morph;
				break;
			default:
				continue;
			}
			track.interpolation = Animation_Interpolation::Linear;
			track.keys.reserve(source_track.keys.size());
			for (const Fbx_Animation_Key& source_key : source_track.keys)
			{
				Animation_Key key;
				key.time = source_key.time;
				for (size_t component = 0; component < 4; ++component)
					key.value[component] = source_key.value[component];
				track.keys.push_back(key);
			}
			clip.tracks.push_back(std::move(track));
		}
		//时长须覆盖全部关键帧（浮点舍入余量）
		const float key_time_max = animation_clip_key_time_max(clip);
		if (!std::isfinite(clip.duration) || clip.duration < key_time_max)
			clip.duration = key_time_max;
		//整体合法性校验
		if (!animation_clip_valid(clip))
			return false;
		receiver = std::move(clip);
		return true;
	}

	//从 FBX 文件加载动画片段
	bool fbx_animation_load(const string& path, uint32_t clip_index,
		std::shared_ptr<const Animation_Clip>& clip_out)
	{
		clip_out.reset();
		Fbx_Load_Options options;
		options.load_skeleton = false;
		Fbx_Asset asset;
		if (!Fbx_Loader::load_file(path, asset, options))
			return false;
		Animation_Clip clip;
		if (!fbx_animation_build(asset, clip_index, clip))
			return false;
		clip_out = std::make_shared<const Animation_Clip>(std::move(clip));
		return true;
	}

	//读取 FBX 动画名称清单
	bool fbx_animation_names(const Fbx_Asset& asset, vector<string>& names_out)
	{
		names_out.clear();
		names_out.reserve(asset.animations.size());
		for (const Fbx_Animation& animation : asset.animations)
			names_out.push_back(animation.name);
		return !names_out.empty();
	}

	//从 FBX 文件读取动画名称清单
	bool fbx_animation_names_load(const string& path, vector<string>& names_out)
	{
		names_out.clear();
		Fbx_Load_Options options;
		options.load_skeleton = false;
		Fbx_Asset asset;
		if (!Fbx_Loader::load_file(path, asset, options))
			return false;
		return fbx_animation_names(asset, names_out);
	}
}
