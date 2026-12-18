//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取导入器内部声明
#include "导入器内部.h"
//获取资产标识与元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取路径规范化
#include "Engine/EngineFoundation/src/detail/methods/文件路径规范化.h"
//获取整文件读取与存在性检查
#include "Engine/EngineFoundation/src/detail/methods/文件路径可用性校验.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//相对路径
		std::string import_source_relative(const std::string& path_text, const std::string& root)
		{
			//规范化源路径
			const path file = path_normalize(string_to_path(path_text));
			//未给根只取文件名
			if (root.empty())
				return path_to_string(file.filename());
			//根目录相对路径
			const path root_path = path_normalize(string_to_path(root));
			std::string text = path_to_string(file.lexically_relative(root_path));
			//统一分隔符
			for (char& ch : text)
			{
				if (ch == '\\')
					ch = '/';
			}
			return text;
		}

		//整文件 JSON 读取
		bool import_json_read(const std::string& path_text, nlohmann::json& out)
		{
			//整文件字节
			std::vector<unsigned char> bytes;
			error_code code;
			if (!file_read_whole(path_text, bytes, code))
				return false;
			//构造文本并解析（失败不抛异常）
			const std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			out = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
			return !out.is_discarded();
		}

		//按路径收集依赖
		void import_dependency_collect(const std::string& absolute_path,
			std::vector<Asset_Id>& dependencies)
		{
			//读取所指资产的 meta
			Asset_Meta meta;
			if (!asset_meta_read(asset_meta_path(absolute_path), meta))
				return;
			//去重登记
			if (std::find(dependencies.begin(), dependencies.end(), meta.id) == dependencies.end())
				dependencies.push_back(meta.id);
		}

		//按 "@GUID" 文本收集依赖
		void import_dependency_collect_guid(const std::string& token,
			std::vector<Asset_Id>& dependencies)
		{
			//必须为 '@' ＋ 32 位标识
			if (token.size() != 33 || token.front() != '@')
				return;
			//解析标识
			Asset_Id id{};
			if (!asset_id_parse(token.substr(1), id))
				return;
			//去重登记
			if (std::find(dependencies.begin(), dependencies.end(), id) == dependencies.end())
				dependencies.push_back(id);
		}

		//校验通过后的收尾
		bool import_finish(const std::string& path_text, Asset_Type type,
			const Import_Options& options, Import_Report& out)
		{
			//类型与相对路径
			out.type = type;
			out.source = import_source_relative(path_text, options.root);
			if (out.source.empty())
			{
				out.ok = false;
				out.message = "无法计算相对路径";
				return false;
			}

			//内容哈希
			uint64_t hash = 0;
			if (asset_file_hash(path_text, hash))
			{
				out.content_hash = hash;
				out.content_hash_valid = true;
			}

			//已有 meta（决定是否沿用标识）
			const std::string meta_path = asset_meta_path(path_text);
			Asset_Meta existing;
			const bool has_existing = asset_meta_read(meta_path, existing);
			const Asset_Id id = (has_existing && options.keep_existing_meta)
				? existing.id : asset_id_generate();

			//组装元数据
			Asset_Meta meta = asset_meta_default_build(id, type, out.source);
			meta.content_hash = out.content_hash;
			meta.content_hash_valid = out.content_hash_valid;
			meta.import = out.import;
			meta.dependencies = out.dependencies;

			//写出 meta
			if (options.write_meta && !asset_meta_write(meta, meta_path))
			{
				out.ok = false;
				out.message = "meta 写出失败";
				return false;
			}

			//写出报告字段
			out.id = id;
			out.ok = true;
			return true;
		}
	}

	//按扩展名推断资产类型
	bool asset_type_detect(const std::string& path_text, Asset_Type& out)
	{
		//扩展名转小写
		std::string extension = detail::path_to_string(
			detail::string_to_path(path_text).extension());
		for (char& ch : extension)
		{
			if (ch >= 'A' && ch <= 'Z')
				ch = static_cast<char>(ch - 'A' + 'a');
		}

		//逐类匹配
		if (extension == ".obj" || extension == ".gltf" || extension == ".glb")
			out = Asset_Type::Mesh;
		else if (extension == ".fbx")
			out = Asset_Type::Fbx;
		else if (extension == ".pmx" || extension == ".pmd")
			out = Asset_Type::Mmd;
		else if (extension == ".mtl")
			out = Asset_Type::Material;
		else if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
			extension == ".bmp" || extension == ".tga" || extension == ".hdr" ||
			extension == ".webp" || extension == ".dds" || extension == ".ktx2")
			out = Asset_Type::Texture;
		else if (extension == ".anim" || extension == ".vmd")
			out = Asset_Type::Animation;
		else if (extension == ".skeleton" || extension == ".skel")
			out = Asset_Type::Skeleton;
		else if (extension == ".level")
			out = Asset_Type::Level;
		else if (extension == ".manifest" || extension == ".scene")
			out = Asset_Type::Manifest;
		else
			return false;
		return true;
	}

	//按指定类型导入
	bool asset_import_file_as(const std::string& path_text, Asset_Type type,
		const Import_Options& options, Import_Report& out)
	{
		//清零报告并记录类型
		out = Import_Report{};
		out.type = type;

		//分派到各类型导入器
		bool ok = false;
		switch (type)
		{
		case Asset_Type::Mesh:
			ok = detail::import_mesh(path_text, options, out);
			break;
		case Asset_Type::Material:
			ok = detail::import_material(path_text, options, out);
			break;
		case Asset_Type::Texture:
			ok = detail::import_texture(path_text, options, out);
			break;
		case Asset_Type::Animation:
			ok = detail::import_animation(path_text, options, out);
			break;
		case Asset_Type::Skeleton:
			ok = detail::import_skeleton(path_text, options, out);
			break;
		case Asset_Type::Level:
			ok = detail::import_level(path_text, options, out);
			break;
		case Asset_Type::Manifest:
			ok = detail::import_manifest(path_text, options, out);
			break;
		case Asset_Type::Fbx:
			ok = detail::import_fbx(path_text, options, out);
			break;
		case Asset_Type::Mmd:
			ok = detail::import_pmx(path_text, options, out);
			break;
		case Asset_Type::Config:
			//配置文件一期只做 JSON 语法校验
			{
				nlohmann::json config;
				ok = detail::import_json_read(path_text, config);
				if (!ok)
					out.message = "配置文件 JSON 非法";
			}
			break;
		}
		//校验失败
		if (!ok)
		{
			out.ok = false;
			return false;
		}
		//收尾（哈希 / 标识 / meta）
		return detail::import_finish(path_text, type, options, out);
	}

	//导入单个文件（自动推断类型）
	bool asset_import_file(const std::string& path_text, const Import_Options& options,
		Import_Report& out)
	{
		//推断类型
		Asset_Type type = Asset_Type::Mesh;
		if (!asset_type_detect(path_text, type))
		{
			out = Import_Report{};
			out.message = "无法从扩展名推断资产类型";
			return false;
		}
		return asset_import_file_as(path_text, type, options, out);
	}

	//批量导入目录
	bool asset_import_tree(const std::string& root, const Import_Options& options,
		Import_Batch_Report& out)
	{
		//清零报告
		out = Import_Batch_Report{};
		//根规范化与校验
		const path root_path = detail::path_normalize(detail::string_to_path(root));
		error_code code;
		if (root_path.empty() || !std::filesystem::exists(root_path, code) ||
			!std::filesystem::is_directory(root_path, code))
			return false;

		//收集待导入文件（跳过 meta）
		std::vector<path> files;
		std::filesystem::recursive_directory_iterator iterator(root_path,
			std::filesystem::directory_options::skip_permission_denied, code);
		const std::filesystem::recursive_directory_iterator end;
		for (; iterator != end; iterator.increment(code))
		{
			//单步异常跳过
			if (code)
			{
				code.clear();
				continue;
			}
			//只收普通文件
			if (!iterator->is_regular_file(code))
			{
				code.clear();
				continue;
			}
			//跳过侧车 meta
			if (iterator->path().extension() == ".meta")
				continue;
			files.push_back(iterator->path());
		}

		//逐条导入（相对路径以本次根为准）
		Import_Options local = options;
		local.root = detail::path_to_string(root_path);
		for (const auto& file : files)
		{
			Import_Report report;
			const std::string path_text = detail::path_to_string(file);
			if (!asset_import_file(path_text, local, report))
			{
				out.failed += 1;
				if (report.message.empty())
					report.message = "导入失败";
				out.reports.push_back(report);
				continue;
			}
			out.imported += 1;
			out.reports.push_back(report);
		}
		return true;
	}

	//从资产库默认选项构造导入选项
	Import_Options import_options_from_library(const Asset_Library& library,
		const std::string& root)
	{
		//取资产库默认选项
		const Asset_Import_Defaults defaults = library.import_defaults_get();
		Import_Options options;
		options.write_meta = defaults.write_meta;
		options.keep_existing_meta = defaults.keep_existing_meta;
		options.texture_max_size = defaults.texture_max_size;
		options.root = root;
		return options;
	}
}
