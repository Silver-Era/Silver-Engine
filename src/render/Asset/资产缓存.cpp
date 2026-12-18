//资产缓存实现：路径键 ＋ 引用计数 ＋ 异步解析（渲染层资源生命周期）
#include "src/render/Asset/资产缓存.h"

//日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//OBJ 解析结果类型（后台线程解析，主线程建资源）
#include "Engine/EngineRenderer/src/render/Asset/资产加载.h"
//FBX / glTF / PMX 渲染加载（按扩展名分派）
#include "Engine/EngineRenderer/src/render/Asset/渲染fbx加载.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染gltf加载.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染pmx加载.h"
//FBX / glTF / PMX / VMD 解析器（异步解析）
#include "Engine/EngineFoundation/src/loader/assets/Fbx_Loader/fbx加载器.h"
#include "Engine/EngineFoundation/src/loader/assets/Gltf_Loader/gltf加载器.h"
#include "Engine/EngineFoundation/src/loader/assets/Pmx_Loader/pmx加载器.h"
#include "Engine/EngineFoundation/src/loader/assets/Vmd_Loader/vmd加载器.h"

//异步任务与容器

namespace SilverEngine
{
	namespace
	{
		//缓存条目（句柄 ＋ 引用计数）
		struct 缓存条目
		{
			//资源句柄
			uint64_t handle = 0;
			//引用计数（≥ 1）
			uint32_t refs = 0;
		};

		//某个渲染器实例的两类缓存
		struct 渲染器缓存
		{
			//网格缓存（键形如 "mesh:<路径>"）
			std::map<std::string, 缓存条目> mesh;
			//纹理缓存（键形如 "texture:<路径>"）
			std::map<std::string, 缓存条目> texture;
			//材质库缓存（键形如 "material:<路径>"）
			struct 材质条目
			{
				//材质句柄集合
				std::vector<Material_Handle> handles;
				//材质创建时一并产生的贴图句柄（FBX / glTF；卸载时一并释放）
				std::vector<uint64_t> textures;
				//引用计数（≥ 1）
				uint32_t refs = 0;
			};
			std::map<std::string, 材质条目> material;
			//动画片段缓存（键形如 "anim:<路径>"）
			struct 动画条目
			{
				//片段（共享所有权）
				std::shared_ptr<Animation_Clip> clip;
				//引用计数（≥ 1）
				uint32_t refs = 0;
			};
			std::map<std::string, 动画条目> animation;
		};

		//异步解析格式
		enum class 异步格式
		{
			//OBJ
			obj,
			//FBX
			fbx,
			//glTF / GLB
			gltf,
			//PMX（2026-12-18 新增）
			pmx
		};

		/*
		异步网格任务状态
		future 完成后才读取 data / fbx / gltf；handle / built 只在主线程轮询里写，故无需加锁。
		*/
		struct 异步网格状态
		{
			//后台解析任务（结果为「是否解析成功」）
			std::future<bool> future;
			//解析格式
			异步格式 format = 异步格式::obj;
			//解析结果（OBJ：顶点 / 索引 / 分段 / 材质名）
			Mesh_File_Data data;
			//解析结果（FBX）
			Fbx_Asset fbx;
			//解析结果（glTF / GLB）
			Gltf_Asset gltf;
			//解析结果（PMX）
			Pmx_Asset pmx;
			//是否已取过 future 结果
			bool settled = false;
			//解析是否成功
			bool parse_ok = false;
			//是否已在主线程建好网格
			bool built = false;
			//建好的网格句柄
			Mesh_Handle handle = 0;
		};

		//按渲染器实例索引的缓存表（进程内单线程使用）
		std::map<const Renderer*, 渲染器缓存> 缓存表;

		//取（必要时创建）指定渲染器的缓存
		渲染器缓存& 缓存取值(const Renderer& renderer)
		{
			return 缓存表[&renderer];
		}

		/*
		缓存键（第四百二十五轮口径）
		形如「前缀:归一化路径」：分隔符统一为 '/'、ASCII 字母转小写（Windows 路径不区分大小写）。
		*/
		std::string 缓存键构建(const char* prefix, const std::string& path)
		{
			std::string key(prefix);
			key.push_back(':');
			key.reserve(key.size() + path.size());
			for (char ch : path)
			{
				char value = ch;
				//路径分隔符统一
				if (value == '\\')
					value = '/';
				//ASCII 大写转小写（非 ASCII 字节原样保留）
				if (value >= 'A' && value <= 'Z')
					value = static_cast<char>(value - 'A' + 'a');
				key.push_back(value);
			}
			return key;
		}

		//取路径扩展名（小写含点；忽略 # 选择器；无扩展名返回空串）
		std::string 缓存扩展名小写(const std::string& path)
		{
			//剥离 # 选择器（.fbx#0 / .fbx#idle）
			const std::size_t 井号 = path.rfind('#');
			const std::string 文件路径 = 井号 == std::string::npos ? path : path.substr(0, 井号);
			const std::size_t 点 = 文件路径.find_last_of('.');
			if (点 == std::string::npos)
				return std::string();
			std::string extension = 文件路径.substr(点);
			for (char& ch : extension)
				if (ch >= 'A' && ch <= 'Z')
					ch = static_cast<char>(ch - 'A' + 'a');
			return extension;
		}
	}

	//共享加载网格
	bool asset_mesh_shared_load(Renderer& renderer, Mesh_Handle& handle_out, const std::string& path)
	{
		//默认无有效句柄
		handle_out = 0;
		//归一化键
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("mesh", path);
		auto found = 缓存.mesh.find(key);
		//命中：仅引用计数加一
		if (found != 缓存.mesh.end())
		{
			found->second.refs += 1;
			handle_out = static_cast<Mesh_Handle>(found->second.handle);
			return true;
		}
		//首次：按扩展名分派加载后登记（失败不入缓存）
		Mesh_Handle 句柄 = 0;
		const std::string 扩展 = 缓存扩展名小写(path);
		bool 成功 = false;
		if (扩展 == ".fbx")
			成功 = fbx_mesh_load(renderer, path, 句柄);
		else if (扩展 == ".gltf" || 扩展 == ".glb")
			成功 = gltf_mesh_load(renderer, path, 句柄);
		else if (扩展 == ".pmx")
			成功 = pmx_mesh_load(renderer, path, 句柄);
		else
			成功 = renderer.resource().mesh_load_obj(句柄, path);
		if (!成功)
			return false;
		缓存条目 entry;
		entry.handle = 句柄;
		entry.refs = 1;
		缓存.mesh.emplace(key, entry);
		handle_out = 句柄;
		return true;
	}

	//释放共享网格
	void asset_mesh_release(Renderer& renderer, Mesh_Handle handle)
	{
		//无效句柄
		if (handle == 0)
			return;
		渲染器缓存& 缓存 = 缓存取值(renderer);
		//按句柄查找登记项（条目数很少，线性查找足够）
		for (auto it = 缓存.mesh.begin(); it != 缓存.mesh.end(); ++it)
		{
			//跳过非目标项
			if (it->second.handle != handle)
				continue;
			//仍有其它引用：只减计数
			if (it->second.refs > 1)
			{
				it->second.refs -= 1;
				return;
			}
			//归零：删条目后真正卸载
			缓存.mesh.erase(it);
			renderer.resource().mesh_unload(handle);
			return;
		}
		//未登记：按非共享资源处理（兼容混用）
		renderer.resource().mesh_unload(handle);
	}

	//共享加载纹理
	bool asset_texture_shared_load(Renderer& renderer, uint64_t& handle_out, const std::string& path)
	{
		//默认无有效句柄
		handle_out = 0;
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("texture", path);
		auto found = 缓存.texture.find(key);
		//命中：仅引用计数加一
		if (found != 缓存.texture.end())
		{
			found->second.refs += 1;
			handle_out = found->second.handle;
			return true;
		}
		//首次：正常加载后登记
		uint64_t 句柄 = 0;
		if (!renderer.resource().texture_load_file(句柄, path))
			return false;
		缓存条目 entry;
		entry.handle = 句柄;
		entry.refs = 1;
		缓存.texture.emplace(key, entry);
		handle_out = 句柄;
		return true;
	}

	//释放共享纹理
	void asset_texture_release(Renderer& renderer, uint64_t handle)
	{
		//无效句柄
		if (handle == 0)
			return;
		渲染器缓存& 缓存 = 缓存取值(renderer);
		for (auto it = 缓存.texture.begin(); it != 缓存.texture.end(); ++it)
		{
			//跳过非目标项
			if (it->second.handle != handle)
				continue;
			//仍有其它引用：只减计数
			if (it->second.refs > 1)
			{
				it->second.refs -= 1;
				return;
			}
			//归零：删条目后真正卸载
			缓存.texture.erase(it);
			renderer.resource().texture_unload(handle);
			return;
		}
		//未登记：按非共享资源处理
		renderer.resource().texture_unload(handle);
	}

	//当前缓存条目数
	uint32_t asset_cache_count(Renderer& renderer)
	{
		渲染器缓存& 缓存 = 缓存取值(renderer);
		return static_cast<uint32_t>(缓存.mesh.size() + 缓存.texture.size()
			+ 缓存.material.size() + 缓存.animation.size());
	}

	//清空缓存登记
	void asset_cache_clear(Renderer& renderer)
	{
		缓存表.erase(&renderer);
	}

	//提交异步网格加载
	bool asset_mesh_async_load(Renderer& renderer, Asset_Async_Task& task, const std::string& path)
	{
		(void)renderer;
		//路径为空 / 已有在途任务
		if (path.empty() || task.state != nullptr)
			return false;
		//任务状态
		auto state = std::make_shared<异步网格状态>();
		//按扩展名分派后台解析
		const std::string 扩展 = 缓存扩展名小写(path);
		if (扩展 == ".fbx")
		{
			state->format = 异步格式::fbx;
			state->future = std::async(std::launch::async, [state, path]() -> bool
			{
				Fbx_Load_Options 选项;
				选项.load_animation = false;
				return Fbx_Loader::load_file(path, state->fbx, 选项);
			});
		}
		else if (扩展 == ".gltf" || 扩展 == ".glb")
		{
			state->format = 异步格式::gltf;
			state->future = std::async(std::launch::async, [state, path]() -> bool
			{
				return Gltf_Loader::load_file(path, state->gltf);
			});
		}
		else if (扩展 == ".pmx")
		{
			state->format = 异步格式::pmx;
			state->future = std::async(std::launch::async, [state, path]() -> bool
			{
				return Pmx_Loader::load_file(path, state->pmx);
			});
		}
		else
		{
			//后台解析（结果直接写进 state->data；future 的同步语义保证轮询时可见）
			state->future = std::async(std::launch::async, [state, path]() -> bool
			{
				return obj_mesh_load(path, state->data);
			});
		}
		task.state = state;
		return true;
	}

	//轮询异步网格任务
	bool asset_mesh_async_poll(Renderer& renderer, Asset_Async_Task& task, Mesh_Handle& handle_out)
	{
		//默认无句柄
		handle_out = 0;
		//无任务
		if (task.state == nullptr)
			return false;
		auto state = std::static_pointer_cast<异步网格状态>(task.state);
		//已建好：幂等返回
		if (state->built)
		{
			handle_out = state->handle;
			return true;
		}
		//解析失败已定案
		if (state->settled && !state->parse_ok)
			return false;
		//尚未完成
		if (!state->settled)
		{
			//非阻塞查询
			if (state->future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
				return false;
			//取结果（此后 data 才可安全读取）
			state->parse_ok = state->future.get();
			state->settled = true;
			//解析失败
			if (!state->parse_ok)
				return false;
		}
		//成功：主线程按格式建网格
		Mesh_Handle 句柄 = 0;
		if (state->format == 异步格式::fbx)
		{
			//FBX：静态分段或蒙皮网格
			if (!fbx_mesh_build(renderer, state->fbx, 句柄))
				return false;
		}
		else if (state->format == 异步格式::gltf)
		{
			//glTF / GLB：静态分段网格
			if (!gltf_mesh_build(renderer, state->gltf, 句柄))
				return false;
		}
		else if (state->format == 异步格式::pmx)
		{
			//PMX：蒙皮分段网格 ＋ 形态目标
			if (!pmx_mesh_build(renderer, state->pmx, 句柄))
				return false;
		}
		else if (state->data.sections.empty())
		{
			//无分段：按纯网格创建
			if (!renderer.resource().mesh_load(句柄, state->data.data))
				return false;
		}
		else
		{
			//有分段：逐段提交
			if (!renderer.resource().mesh_load_sections(句柄, state->data.data,
				state->data.sections.data(), static_cast<uint32_t>(state->data.sections.size())))
				return false;
		}
		state->handle = 句柄;
		state->built = true;
		handle_out = 句柄;
		return true;
	}

	//共享加载材质库
	bool asset_material_library_load(Renderer& renderer, const std::string& path,
		std::vector<Material_Handle>& handles_out)
	{
		//默认无句柄
		handles_out.clear();
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("material", path);
		auto found = 缓存.material.find(key);
		//命中：仅引用计数加一
		if (found != 缓存.material.end())
		{
			found->second.refs += 1;
			handles_out = found->second.handles;
			return true;
		}
		//首次：按扩展名分派解析并登记
		std::vector<Material_Handle> handles;
		std::vector<uint64_t> textures;
		const std::string 扩展 = 缓存扩展名小写(path);
		bool 成功 = false;
		if (扩展 == ".fbx")
			成功 = fbx_material_load(renderer, path, handles, nullptr, &textures);
		else if (扩展 == ".gltf" || 扩展 == ".glb")
			成功 = gltf_material_load(renderer, path, handles, nullptr, &textures);
		else if (扩展 == ".pmx")
			成功 = pmx_material_load(renderer, path, handles, nullptr, &textures);
		else
			成功 = renderer.resource().material_load_mtl(handles, path);
		if (!成功)
			return false;
		渲染器缓存::材质条目 entry;
		entry.handles = handles;
		entry.textures = std::move(textures);
		entry.refs = 1;
		缓存.material.emplace(key, entry);
		handles_out = handles;
		return true;
	}

	//释放材质库
	void asset_material_library_release(Renderer& renderer, const std::string& path)
	{
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("material", path);
			auto found = 缓存.material.find(key);
		if (found == 缓存.material.end())
			return;
		//仍有其它引用：只减计数
		if (found->second.refs > 1)
		{
			found->second.refs -= 1;
			return;
		}
		//归零：卸载全部材质与配套贴图并删条目
		for (Material_Handle handle : found->second.handles)
			renderer.resource().material_unload(handle);
		for (uint64_t texture : found->second.textures)
			renderer.resource().texture_unload(texture);
		缓存.material.erase(found);
	}

	//共享加载动画片段
	bool asset_animation_shared_load(Renderer& renderer, const std::string& path,
		std::shared_ptr<Animation_Clip>& clip_out)
	{
		//默认无片段
		clip_out.reset();
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("anim", path);
		auto found = 缓存.animation.find(key);
		//命中：仅引用计数加一
		if (found != 缓存.animation.end())
		{
			found->second.refs += 1;
			clip_out = found->second.clip;
			return true;
		}
		//首次：按格式分派解析并登记（禁用抛出式分配）
		std::shared_ptr<Animation_Clip> clip(new(std::nothrow) Animation_Clip());
		if (!clip)
			return false;
		//分离可选选择器（.fbx#下标 / .fbx#动画名）
		std::string 文件路径 = path;
		std::string 选择器;
		const std::size_t 井号 = path.rfind('#');
		if (井号 != std::string::npos)
		{
			文件路径 = path.substr(0, 井号);
			选择器 = path.substr(井号 + 1);
		}
		if (缓存扩展名小写(文件路径) == ".fbx")
		{
			//FBX 动画：解析一次后按选择器选段（缺省首段）
			Fbx_Load_Options 选项;
			选项.load_skeleton = false;
			Fbx_Asset 资产;
			if (!Fbx_Loader::load_file(文件路径, 资产, 选项))
				return false;
			uint32_t 下标 = 0;
			if (!选择器.empty())
			{
				//判断是否纯数字
				bool 纯数字 = true;
				for (char 字符 : 选择器)
					if (字符 < '0' || 字符 > '9')
						纯数字 = false;
				if (纯数字)
				{
					//数字选择器按下标解析（限制合理范围避免溢出）
					for (char 字符 : 选择器)
					{
						下标 = 下标 * 10u + static_cast<uint32_t>(字符 - '0');
						if (下标 > 100000u)
							return false;
					}
				}
				else
				{
					//名称选择器按动画名匹配
					bool 命中 = false;
					for (std::size_t 索引 = 0; 索引 < 资产.animations.size(); ++索引)
						if (资产.animations[索引].name == 选择器)
						{
							下标 = static_cast<uint32_t>(索引);
							命中 = true;
							break;
						}
					if (!命中)
						return false;
				}
			}
			if (!fbx_animation_build(资产, 下标, *clip))
				return false;
		}
		else if (缓存扩展名小写(文件路径) == ".vmd")
		{
			//VMD 动画：解析后转换（单片段）
			std::shared_ptr<const Animation_Clip> loaded;
			if (!vmd_animation_load(文件路径, loaded))
				return false;
			*clip = *loaded;
		}
		else if (缓存扩展名小写(文件路径) == ".gltf" || 缓存扩展名小写(文件路径) == ".glb")
		{
			//glTF 动画：解析一次后按选择器选段（缺省首段）
			Gltf_Asset 资产;
			if (!Gltf_Loader::load_file(文件路径, 资产))
				return false;
			uint32_t 下标 = 0;
			if (!选择器.empty())
			{
				bool 纯数字 = true;
				for (char 字符 : 选择器)
					if (字符 < '0' || 字符 > '9')
						纯数字 = false;
				if (纯数字)
				{
					for (char 字符 : 选择器)
					{
						下标 = 下标 * 10u + static_cast<uint32_t>(字符 - '0');
						if (下标 > 100000u)
							return false;
					}
				}
				else
				{
					bool 命中 = false;
					for (std::size_t 索引 = 0; 索引 < 资产.animations.size(); ++索引)
						if (资产.animations[索引].name == 选择器)
						{
							下标 = static_cast<uint32_t>(索引);
							命中 = true;
							break;
						}
					if (!命中)
						return false;
				}
			}
			if (!gltf_animation_build(资产, 下标, *clip))
				return false;
		}
		else if (!animation_clip_load_file(path, *clip))
			return false;
		渲染器缓存::动画条目 entry;
		entry.clip = clip;
		entry.refs = 1;
		缓存.animation.emplace(key, entry);
		clip_out = clip;
		return true;
	}

	//释放动画片段
	void asset_animation_release(Renderer& renderer, const std::string& path)
	{
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建("anim", path);
		auto found = 缓存.animation.find(key);
		if (found == 缓存.animation.end())
			return;
		//仍有其它引用：只减计数
		if (found->second.refs > 1)
		{
			found->second.refs -= 1;
			return;
		}
		//归零：移除条目（片段由共享指针释放）
		缓存.animation.erase(found);
	}

	//强制移除缓存条目并卸载资源
	bool asset_cache_entry_evict(Renderer& renderer, const char* kind, const std::string& path)
	{
		渲染器缓存& 缓存 = 缓存取值(renderer);
		const std::string key = 缓存键构建(kind, path);
		const std::string kind_text(kind);

		//网格
		if (kind_text == "mesh")
		{
			auto found = 缓存.mesh.find(key);
			if (found == 缓存.mesh.end())
				return false;
			renderer.resource().mesh_unload(static_cast<Mesh_Handle>(found->second.handle));
			缓存.mesh.erase(found);
			return true;
		}
		//纹理
		if (kind_text == "texture")
		{
			auto found = 缓存.texture.find(key);
			if (found == 缓存.texture.end())
				return false;
			renderer.resource().texture_unload(found->second.handle);
			缓存.texture.erase(found);
			return true;
		}
		//材质库
		if (kind_text == "material")
		{
			auto found = 缓存.material.find(key);
			if (found == 缓存.material.end())
				return false;
			for (Material_Handle handle : found->second.handles)
				renderer.resource().material_unload(handle);
			for (uint64_t texture : found->second.textures)
				renderer.resource().texture_unload(texture);
			缓存.material.erase(found);
			return true;
		}
		//动画片段
		if (kind_text == "anim")
		{
			auto found = 缓存.animation.find(key);
			if (found == 缓存.animation.end())
				return false;
			缓存.animation.erase(found);
			return true;
		}
		return false;
	}
}
