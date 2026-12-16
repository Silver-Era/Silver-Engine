//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取导入器内部声明
#include "导入器内部.h"
//获取图像加载器
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//文本转小写
		std::string texture_name_lower(std::string text)
		{
			for (char& ch : text)
			{
				if (ch >= 'A' && ch <= 'Z')
					ch = static_cast<char>(ch - 'A' + 'a');
			}
			return text;
		}

		//是否为 2 的幂
		bool texture_power_of_two(uint32_t value)
		{
			return value != 0 && (value & (value - 1)) == 0;
		}

		//纹理导入（深度校验 ＋ 设置推断）
		bool import_texture(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			//探测文件头
			Texture_Image_Info info;
			if (!texture_image_probe(path_text, info))
			{
				out.message = "图像探测失败";
				return false;
			}
			//完整解码（真实校验像素数据与尺寸上限）
			std::vector<uint8_t> pixels;
			std::string error;
			if (!texture_image_load(path_text, pixels, info, &error, options.texture_max_size))
			{
				out.message = error.empty() ? "图像解码失败" : error;
				return false;
			}

			//按文件名推断用途（下划线约定：_n 法线 / _r 粗糙度 / _m 金属度 / _ao 环境光遮蔽等）
			const std::string name = texture_name_lower(path_to_string(
				string_to_path(path_text).stem()));
			std::string texture_type = "color";
			bool srgb = true;
			if (name.find("_n") != std::string::npos ||
				name.find("normal") != std::string::npos ||
				name.find("_nor") != std::string::npos)
			{
				texture_type = "normal";
				srgb = false;
			}
			else if (name.find("_r") != std::string::npos ||
				name.find("roughness") != std::string::npos ||
				name.find("_m") != std::string::npos ||
				name.find("metallic") != std::string::npos ||
				name.find("_ao") != std::string::npos ||
				name.find("height") != std::string::npos)
			{
				texture_type = "linear";
				srgb = false;
			}

			//导入设置（一期只记录，渲染侧二期消费）
			out.import = nlohmann::json::object({
				{"texture_type", texture_type},
				{"srgb", srgb},
				{"generate_mips", true},
				{"wrap", "repeat"},
				{"filter", "linear"},
				{"width", info.width},
				{"height", info.height},
				{"channels", info.channels},
				{"bits", info.bits_per_channel},
				{"hdr", info.is_hdr}
				});
			out.item_count = info.width;

			//告警
			if (!texture_power_of_two(info.width) || !texture_power_of_two(info.height))
				out.warnings.push_back("尺寸非 2 的幂");
			if (info.width > 4096 || info.height > 4096)
				out.warnings.push_back("尺寸超过 4096");
			if (info.is_hdr)
				out.warnings.push_back("HDR 纹理需渲染侧按浮点格式解码");
			return true;
		}
	}
}
