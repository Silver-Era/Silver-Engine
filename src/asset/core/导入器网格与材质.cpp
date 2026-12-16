//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取导入器内部声明
#include "导入器内部.h"
//获取 OBJ 解析器
#include "Engine/EngineFoundation/src/loader/assets/Mesh_Loader/网格加载器.h"
//获取 glTF 解析器
#include "Engine/EngineFoundation/src/loader/assets/Gltf_Loader/gltf加载器.h"
//获取 MTL 解析器
#include "Engine/EngineFoundation/src/loader/assets/Mtl_Loader/材质加载器.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取路径规范化
#include "Engine/EngineFoundation/src/detail/methods/文件路径规范化.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//网格导入
		bool import_mesh(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//扩展名转小写
			std::string extension = path_to_string(string_to_path(path_text).extension());
			for (char& ch : extension)
			{
				if (ch >= 'A' && ch <= 'Z')
					ch = static_cast<char>(ch - 'A' + 'a');
			}

			//glTF / GLB 静态子集
			if (extension == ".gltf" || extension == ".glb")
			{
				Gltf_Asset asset;
				if (!Gltf_Loader::load_file(path_text, asset))
				{
					out.message = "glTF 解析失败";
					return false;
				}
				//统计图元数量
				uint32_t primitive_count = 0;
				for (const auto& mesh : asset.meshes)
					primitive_count += static_cast<uint32_t>(mesh.primitives.size());
				out.item_count = primitive_count;
				out.import = nlohmann::json::object({ {"format", "gltf"} });
				return true;
			}

			//OBJ
			Mesh_File_Data data;
			if (!Mesh_Loader::load_file(path_text, data))
			{
				out.message = "OBJ 解析失败";
				return false;
			}
			//统计顶点数与分段数
			out.item_count = static_cast<uint32_t>(data.data.vertices.size());
			out.import = nlohmann::json::object({
				{"format", "obj"},
				{"sections", static_cast<uint32_t>(data.sections.size())}
				});
			return true;
		}

		//材质导入
		bool import_material(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//解析 MTL
			std::vector<Mtl_Material> materials;
			if (!Mtl_Loader::load_file(path_text, materials))
			{
				out.message = "MTL 解析失败";
				return false;
			}
			out.item_count = static_cast<uint32_t>(materials.size());

			//贴图依赖（相对 MTL 所在目录）
			const std::filesystem::path base = string_to_path(path_text).parent_path();
			for (const auto& material : materials)
			{
				for (const auto& texture_path : { material.diffuse_map, material.normal_map })
				{
					//无贴图
					if (texture_path.empty())
						continue;
					//解析为绝对路径后收集依赖
					const std::string absolute = path_to_string(
						path_normalize(base / string_to_path(texture_path)));
					import_dependency_collect(absolute, out.dependencies);
				}
			}
			return true;
		}
	}
}
