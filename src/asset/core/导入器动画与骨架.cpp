//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取导入器内部声明
#include "导入器内部.h"
//获取骨架资产
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/骨骼资产.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//动画片段 JSON 合法性（与渲染层 animation_clip_build 同口径的静态子集校验）
		bool animation_json_valid(const nlohmann::json& config)
		{
			//顶层必须为对象
			if (!config.is_object())
				return false;
			//时长：非负有限
			if (!config.contains("duration") || !config["duration"].is_number())
				return false;
			const double duration = config["duration"].get<double>();
			if (!std::isfinite(duration) || duration < 0.0)
				return false;
			//轨道：非空数组
			if (!config.contains("tracks") || !config["tracks"].is_array() || config["tracks"].empty())
				return false;

			//逐轨道校验
			for (const auto& track : config["tracks"])
			{
				if (!track.is_object())
					return false;
				//骨骼名非空
				if (!track.contains("bone") || !track["bone"].is_string() ||
					track["bone"].get<std::string>().empty())
					return false;
				//通道（可选）必须为已知值
				if (track.contains("channel"))
				{
					if (!track["channel"].is_string())
						return false;
					const std::string channel = track["channel"].get<std::string>();
					if (channel != "translation" && channel != "rotation" && channel != "scale")
						return false;
				}
				//插值（可选）必须为已知值
				if (track.contains("interpolation"))
				{
					if (!track["interpolation"].is_string())
						return false;
					const std::string interpolation = track["interpolation"].get<std::string>();
					if (interpolation != "linear" && interpolation != "step" && interpolation != "smooth")
						return false;
				}
				//关键帧：非空数组
				if (!track.contains("keys") || !track["keys"].is_array() || track["keys"].empty())
					return false;

				//关键帧时间严格递增、值有限
				double last_time = -1.0;
				for (const auto& key : track["keys"])
				{
					if (!key.is_object() || !key.contains("time") || !key["time"].is_number())
						return false;
					const double time = key["time"].get<double>();
					if (!std::isfinite(time) || time < 0.0 || time <= last_time)
						return false;
					last_time = time;
					//值：3 或 4 个有限数
					if (!key.contains("value") || !key["value"].is_array())
						return false;
					const auto& value = key["value"];
					if (value.size() != 3 && value.size() != 4)
						return false;
					for (const auto& element : value)
					{
						if (!element.is_number() || !std::isfinite(element.get<double>()))
							return false;
					}
				}
			}
			return true;
		}

		//动画片段导入
		bool import_animation(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//读取 JSON
			nlohmann::json config;
			if (!import_json_read(path_text, config))
			{
				out.message = "动画 JSON 非法";
				return false;
			}
			//静态校验
			if (!animation_json_valid(config))
			{
				out.message = "动画片段字段非法";
				return false;
			}
			//统计轨道数与时长为导入设置
			out.item_count = static_cast<uint32_t>(config["tracks"].size());
			out.import = nlohmann::json::object({
				{"format", "anim"},
				{"duration", config["duration"].get<double>()},
				{"tracks", static_cast<uint32_t>(config["tracks"].size())}
				});
			return true;
		}

		//骨架资产导入
		bool import_skeleton(const std::string& path_text, const Import_Options& options,
			Import_Report& out)
		{
			(void)options;
			//按系统层骨骼资产加载器校验
			Skeleton_Asset asset;
			if (!Skeleton_Asset::load_file(path_text, asset))
			{
				out.message = "骨架资产解析失败";
				return false;
			}
			//统计骨骼数量
			out.item_count = asset.bone_count();
			out.import = nlohmann::json::object({
				{"format", "skeleton"},
				{"bones", asset.bone_count()}
				});
			return true;
		}
	}
}
