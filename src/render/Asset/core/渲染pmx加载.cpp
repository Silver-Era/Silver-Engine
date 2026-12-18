//获取 PMX / VMD 渲染加载声明
#include "src/render/Asset/渲染pmx加载.h"
//获取模块局部命名空间使用
#include "src/render/Asset/局部命名空间使用.h"
//获取系统层 PMX 骨架转换
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/pmx骨架转换.h"
//获取单演员骨骼数上限
#include "src/render/Animation/动画数据.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace
	{
		//取文件所在目录（保留末尾分隔符；无目录返回空串）
		string pmx_directory_of(const string& path)
		{
			const size_t cut = path.find_last_of("/\\");
			if (cut == string::npos)
				return string();
			return path.substr(0, cut + 1);
		}

		//数值夹到 [0, 1]
		float pmx_clamp_unit(float value)
		{
			if (!std::isfinite(value))
				return 0.0f;
			if (value < 0.0f)
				return 0.0f;
			if (value > 1.0f)
				return 1.0f;
			return value;
		}

		//相对路径拼接到基准目录（绝对路径原样返回）
		string pmx_path_join(const string& base_dir, const string& relative)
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

		//从基准目录按候选文件名依次尝试加载贴图（全部失败返回 0）
		uint64_t pmx_texture_load_candidates(Renderer& renderer, const string& base_dir,
			const vector<string>& candidates)
		{
			for (const string& candidate : candidates)
			{
				uint64_t handle = 0;
				if (renderer.resource().texture_load_file(handle, candidate))
					return handle;
			}
			return 0;
		}

		//加载 PMX 纹理表指定下标的贴图（相对 PMX 所在目录；失败返回 0）
		uint64_t pmx_texture_load(Renderer& renderer, const Pmx_Asset& asset, int32_t texture_index,
			const string& base_dir)
		{
			//下标越界
			if (texture_index < 0 || static_cast<size_t>(texture_index) >= asset.textures.size())
				return 0;
			const string& relative = asset.textures[static_cast<size_t>(texture_index)];
			if (relative.empty())
				return 0;
			vector<string> candidates;
			candidates.push_back(pmx_path_join(base_dir, relative));
			const size_t cut = relative.find_last_of('/');
			if (cut != string::npos)
			{
				const string filename = relative.substr(cut + 1);
				candidates.push_back(pmx_path_join(base_dir, filename));
				candidates.push_back(filename);
			}
			else
				candidates.push_back(relative);
			const uint64_t handle = pmx_texture_load_candidates(renderer, base_dir, candidates);
			if (handle == 0)
				logger.warn("渲染PMX:: 外部贴图加载失败（{}）", relative);
			return handle;
		}

		/*
		加载共享 toon 渐变贴图（PMX 共享 toon 序号 0..9 对应 toon01..toon10）
		MMD 常见命名同时存在无前导零（toon3.png）与两位补零（toon03.bmp）两种，按候选依次尝试。
		*/
		uint64_t pmx_shared_toon_load(Renderer& renderer, const string& base_dir, int32_t shared_index)
		{
			if (shared_index < 0 || shared_index > 9)
				return 0;
			vector<string> candidates;
			candidates.push_back(std::format("{}toon{}.png", base_dir, shared_index + 1));
			candidates.push_back(std::format("{}toon{:02d}.png", base_dir, shared_index + 1));
			candidates.push_back(std::format("{}toon{}.bmp", base_dir, shared_index + 1));
			candidates.push_back(std::format("{}toon{:02d}.bmp", base_dir, shared_index + 1));
			return pmx_texture_load_candidates(renderer, base_dir, candidates);
		}
	}

	//网格构建（PMX 顶点与分段 → 蒙皮分段网格 ＋ 形态目标）
	bool pmx_mesh_build(Renderer& renderer, const Pmx_Asset& asset, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		//默认无结果
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		const Pmx_Mesh& mesh = asset.mesh;
		//空网格
		if (mesh.vertices.empty() || mesh.indices.empty())
		{
			logger.warn("渲染PMX:: 资产不含可用网格");
			return false;
		}
		//骨骼数（蒙皮网格需要至少一根骨骼）
		const uint32_t bone_count = static_cast<uint32_t>(asset.bones.size());
		if (bone_count == 0)
		{
			logger.warn("渲染PMX:: 模型不含骨骼，无法建立蒙皮网格");
			return false;
		}

		//顶点转换（四槽关节与归一化权重 → u16 权重）
		Skinned_Mesh_Data merged;
		merged.vertices.reserve(mesh.vertices.size());
		for (const Pmx_Vertex& source : mesh.vertices)
		{
			Skinned_Vertex vertex{};
			for (size_t component = 0; component < 3; ++component)
			{
				vertex.position[component] = source.position[component];
				vertex.normal[component] = source.normal[component];
			}
			for (size_t component = 0; component < 2; ++component)
				vertex.uv[component] = source.uv[component];
			for (size_t slot = 0; slot < 4; ++slot)
			{
				vertex.joint[slot] = source.joint[slot];
				const float weight = pmx_clamp_unit(source.weight[slot]);
				vertex.weight[slot] = static_cast<uint16_t>(weight * 65535.0f + 0.5f);
			}
			merged.vertices.push_back(vertex);
		}
		merged.indices = mesh.indices;

		//分段转换（材质下标越界 / 无材质回落 0）
		vector<Mesh_Section> sections;
		sections.reserve(mesh.sections.size());
		for (const Pmx_Section& source : mesh.sections)
		{
			Mesh_Section section;
			section.first_index = source.first_index;
			section.index_count = source.index_count;
			section.material = source.material >= 0 ? static_cast<uint32_t>(source.material) : 0u;
			sections.push_back(section);
		}

		//形态目标集合
		Morph_Set morph_set;
		morph_set.targets = asset.morph_targets;

		//创建网格（有形态目标走形态路径，否则普通蒙皮分段）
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

	//从 PMX 文件创建网格
	bool pmx_mesh_load(Renderer& renderer, const string& path, Mesh_Handle& mesh_out,
		bool* skinned_out, uint32_t* bone_count_out)
	{
		//默认无结果
		mesh_out = 0;
		if (skinned_out != nullptr)
			*skinned_out = false;
		if (bone_count_out != nullptr)
			*bone_count_out = 0;
		Pmx_Asset asset;
		if (!Pmx_Loader::load_file(path, asset))
			return false;
		return pmx_mesh_build(renderer, asset, mesh_out, skinned_out, bone_count_out);
	}

	//材质构建（由已解析的 Pmx_Asset 创建材质与贴图）
	bool pmx_material_build(Renderer& renderer, const Pmx_Asset& asset, const string& base_dir,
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
		//贴图缓存（纹理表下标 → 句柄；0 表示加载失败）
		std::unordered_map<int32_t, uint64_t> texture_cache;
		auto resolve_texture = [&](int32_t texture_index) -> uint64_t
		{
			if (texture_index < 0 || static_cast<size_t>(texture_index) >= asset.textures.size())
				return 0;
			auto cached = texture_cache.find(texture_index);
			if (cached != texture_cache.end())
				return cached->second;
			const uint64_t handle = pmx_texture_load(renderer, asset, texture_index, base_dir);
			texture_cache.emplace(texture_index, handle);
			if (handle != 0)
				created_textures.push_back(handle);
			return handle;
		};
		//共享 toon 缓存（序号 → 句柄）
		std::unordered_map<int32_t, uint64_t> shared_toon_cache;
		auto resolve_shared_toon = [&](int32_t shared_index) -> uint64_t
		{
			auto cached = shared_toon_cache.find(shared_index);
			if (cached != shared_toon_cache.end())
				return cached->second;
			const uint64_t handle = pmx_shared_toon_load(renderer, base_dir, shared_index);
			shared_toon_cache.emplace(shared_index, handle);
			if (handle != 0)
				created_textures.push_back(handle);
			return handle;
		};

		for (size_t index = 0; index < asset.materials.size(); ++index)
		{
			const Pmx_Material& source = asset.materials[index];
			Material_Data data;
			//反照率贴图与色调（有贴图时用白色避免默认漫反射灰压暗贴图，仅取 alpha）
			const uint64_t base_texture = resolve_texture(source.texture_index);
			data.texture = base_texture;
			data.tint_override = true;
			const float diffuse_alpha = pmx_clamp_unit(source.diffuse[3]);
			if (base_texture != 0)
			{
				data.tint[0] = 1.0f;
				data.tint[1] = 1.0f;
				data.tint[2] = 1.0f;
				data.tint[3] = diffuse_alpha;
			}
			else
			{
				data.tint[0] = pmx_clamp_unit(source.diffuse[0]);
				data.tint[1] = pmx_clamp_unit(source.diffuse[1]);
				data.tint[2] = pmx_clamp_unit(source.diffuse[2]);
				data.tint[3] = diffuse_alpha;
			}
			//PBR 标量（MMD 材质不走写实金属，粗糙度取中高值）
			data.pbr_override = true;
			data.pbr_roughness = 0.65f;
			data.pbr_metallic = 0.0f;
			/*
			逐物体卡通覆盖（复用渲染层现有卡通能力）
			MMD 材质不继承场景全局色阶量化；toon ramp 贴图启用时由片元按 ramp 采样替代量化，
			未启用时 toon_steps = 0 保持纯兰伯特。
			*/
			data.toon_override = true;
			data.toon_steps = 0.0f;
			data.toon_rim = 0.0f;
			data.toon_specular = 0.0f;
			data.toon_shadow_tint[0] = 1.0f;
			data.toon_shadow_tint[1] = 1.0f;
			data.toon_shadow_tint[2] = 1.0f;
			//toon ramp（模型内贴图或共享 toon）
			if (source.toon_flag == 0)
				data.toon_ramp_texture = resolve_texture(source.toon_index);
			else if (source.toon_flag == 1)
				data.toon_ramp_texture = resolve_shared_toon(source.toon_index);
			//sphere map（模式 0 = 关闭；1 = 乘算；2 / 3 = 加算近似）
			if (source.sphere_texture_index >= 0 && source.sphere_mode != 0)
			{
				data.sphere_texture = resolve_texture(source.sphere_texture_index);
				data.sphere_mode = source.sphere_mode == 1 ? 1 : 2;
			}
			//双面渲染（绘制标志 bit0 = 背面剔除关闭）
			data.double_sided = (source.flags & 0x01u) != 0;
			//透明混合（diffuse alpha < 1 时走 Alpha 混合档）
			if (diffuse_alpha < 0.999f)
				data.blend = Blend_Mode::Alpha;
			//创建材质
			Material_Handle handle = 0;
			if (!renderer.resource().material_load(handle, data))
			{
				logger.warn("渲染PMX:: 材质 {} 创建失败，回退本次已建资源", source.name);
				for (Material_Handle created : created_materials)
					renderer.resource().material_unload(created);
				for (uint64_t texture : created_textures)
					renderer.resource().texture_unload(texture);
				materials_out.clear();
				if (names_out != nullptr)
					names_out->clear();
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

	//从 PMX 文件创建材质
	bool pmx_material_load(Renderer& renderer, const string& path,
		vector<Material_Handle>& materials_out, vector<string>* names_out, vector<uint64_t>* textures_out)
	{
		Pmx_Asset asset;
		if (!Pmx_Loader::load_file(path, asset))
		{
			materials_out.clear();
			if (names_out != nullptr)
				names_out->clear();
			if (textures_out != nullptr)
				textures_out->clear();
			return false;
		}
		return pmx_material_build(renderer, asset, pmx_directory_of(path), materials_out, names_out, textures_out);
	}

	//骨架构建（Pmx_Asset → Skeleton_Asset）
	bool pmx_skeleton_build(const Pmx_Asset& asset, Skeleton_Asset& receiver)
	{
		//经系统层转换入口
		if (!pmx_skeleton_asset_build(asset, receiver))
			return false;
		//骨骼数须在单演员上限内
		if (receiver.bone_count() > ANIMATION_ACTOR_BONES_MAX)
		{
			logger.warn("渲染PMX:: 骨架骨骼数 {} 超出单演员上限 {}", receiver.bone_count(),
				ANIMATION_ACTOR_BONES_MAX);
			receiver = Skeleton_Asset{};
			return false;
		}
		return true;
	}

	//从 PMX 文件构建骨架
	bool pmx_skeleton_load(const string& path, Skeleton_Asset& receiver)
	{
		receiver = Skeleton_Asset{};
		Pmx_Asset asset;
		if (!Pmx_Loader::load_file(path, asset))
			return false;
		return pmx_skeleton_build(asset, receiver);
	}

	//动画片段构建（Vmd_Asset → Animation_Clip）
	bool vmd_animation_build(const Vmd_Asset& asset, Animation_Clip& receiver)
	{
		//先清空输出
		receiver = Animation_Clip{};
		Animation_Clip clip;
		clip.name = asset.model_name.empty() ? string("vmd") : asset.model_name;
		clip.duration = asset.duration;
		//骨骼轨道：同一关键帧序列拆成平移与旋转两条轨道
		for (const Vmd_Bone_Track& source : asset.bone_tracks)
		{
			if (source.bone_name.empty() || source.keys.empty())
				continue;
			Animation_Track translation;
			translation.bone = source.bone_name;
			translation.channel = Animation_Channel::Translation;
			translation.interpolation = Animation_Interpolation::Linear;
			Animation_Track rotation;
			rotation.bone = source.bone_name;
			rotation.channel = Animation_Channel::Rotation;
			rotation.interpolation = Animation_Interpolation::Linear;
			translation.keys.reserve(source.keys.size());
			rotation.keys.reserve(source.keys.size());
			for (const Vmd_Bone_Frame& source_key : source.keys)
			{
				Animation_Key translation_key;
				translation_key.time = source_key.time;
				for (size_t component = 0; component < 3; ++component)
					translation_key.value[component] = std::isfinite(source_key.position[component])
						? source_key.position[component] : 0.0f;
				translation.keys.push_back(translation_key);
				Animation_Key rotation_key;
				rotation_key.time = source_key.time;
				for (size_t component = 0; component < 4; ++component)
					rotation_key.value[component] = std::isfinite(source_key.rotation[component])
						? source_key.rotation[component] : (component == 3 ? 1.0f : 0.0f);
				rotation.keys.push_back(rotation_key);
			}
			clip.tracks.push_back(std::move(translation));
			clip.tracks.push_back(std::move(rotation));
		}
		//形态轨道
		for (const Vmd_Morph_Track& source : asset.morph_tracks)
		{
			if (source.morph_name.empty() || source.keys.empty())
				continue;
			Animation_Track morph;
			morph.bone = source.morph_name;
			morph.channel = Animation_Channel::Morph;
			morph.interpolation = Animation_Interpolation::Linear;
			morph.keys.reserve(source.keys.size());
			for (const Vmd_Morph_Frame& source_key : source.keys)
			{
				Animation_Key key;
				key.time = source_key.time;
				key.value[0] = std::isfinite(source_key.weight) ? source_key.weight : 0.0f;
				morph.keys.push_back(key);
			}
			clip.tracks.push_back(std::move(morph));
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

	//从 VMD 文件加载动画片段
	bool vmd_animation_load(const string& path, std::shared_ptr<const Animation_Clip>& clip_out)
	{
		clip_out.reset();
		Vmd_Asset asset;
		if (!Vmd_Loader::load_file(path, asset))
			return false;
		Animation_Clip clip;
		if (!vmd_animation_build(asset, clip))
			return false;
		clip_out = std::make_shared<const Animation_Clip>(std::move(clip));
		return true;
	}
}
