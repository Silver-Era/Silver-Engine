#include "../局部命名空间使用.h"
#include "Engine/EngineFoundation/src/detail/methods/package/数据校验工具.h"
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//获取文件读取工具
#include "Engine/EngineFoundation/src/detail/methods/文件路径可用性校验.h"
//获取碰撞配置字段读取工具
#include "src/collision/Common/字段读取.h"

namespace SilverEngine
{
	//引入字段读取工具
	using namespace collision_detail;

	//碰撞空间边界设置
	bool Collision_Proxy::region_boundary_set(const string& path)
	{
		//空间边界配置内容
		json boundary_config;
		//读取空间边界配置
		if (!boundary_config_read(path, boundary_config))
			return false;

		//是否全部空间设置成功
		bool all_set = true;
		//逐个空间设置空间边界
		for (const auto& boundary_data : boundary_config)
		{
			//空间名称
			string region;
			//空间边界网格路径
			string mesh_path;
			//读取空间名称
			if (!text_read(boundary_data, collision_event::field_region, region))
			{
				logger.warn("Collision_Proxy::边界配置缺少有效字段(region)");
				all_set = false;
				continue;
			}
			//读取空间边界网格路径
			if (!text_read(boundary_data, "mesh_path", mesh_path))
			{
				logger.warn("Collision_Proxy::边界配置缺少有效字段(mesh_path)");
				all_set = false;
				continue;
			}

			//查找目标碰撞空间
			Collision_Region* target = backend.region_seek(region);
			//若目标碰撞空间不存在
			if (!target)
			{
				logger.warn("Collision_Proxy::待设置边界的碰撞空间({})不存在", region);
				all_set = false;
				continue;
			}

			//构建空间边界
			if (!target->boundary_build(mesh_path))
			{
				logger.warn("Collision_Proxy::碰撞空间({})边界构建失败({})", region, mesh_path);
				all_set = false;
			}
		}

		return all_set;
	}

	//配置内容应用
	void Collision_Proxy::config_apply(const json& config)
	{
		//配置内容格式检查
		if (!config.is_object() || !config.contains(collision_event::field_regions) || !config[collision_event::field_regions].is_array())
		{
			logger.warn("Collision_Proxy::配置缺少有效字段(regions)");
			return;
		}

		//逐个应用空间配置
		for (const auto& region_config : config[collision_event::field_regions])
		{
			//空间名称
			string region;
			//读取空间名称
			if (!text_read(region_config, collision_event::field_region, region))
			{
				logger.warn("Collision_Proxy::空间配置缺少有效字段(region)");
				continue;
			}

			//构建碰撞空间
			region_build(region);
			//查找目标碰撞空间
			Collision_Region* target = backend.region_seek(region);
			//若目标碰撞空间不存在则跳过
			if (!target)
				continue;

			//设置空间活跃性
			if (region_config.contains(collision_event::field_active) && region_config[collision_event::field_active].is_boolean())
				region_state_set(region, region_config[collision_event::field_active].get<bool>());

			//设置简略碰撞结果事件开关
			if (region_config.contains(collision_event::field_event_output) && region_config[collision_event::field_event_output].is_boolean())
				region_event_output_set(region, region_config[collision_event::field_event_output].get<bool>());

			//设置空间边界
			if (region_config.contains(collision_event::field_boundary) && region_config[collision_event::field_boundary].is_string())
			{
				//空间边界网格路径
				string mesh_path = region_config[collision_event::field_boundary].get<string>();
				//构建空间边界
				if (!target->boundary_build(mesh_path))
					logger.warn("Collision_Proxy::碰撞空间({})边界构建失败({})", region, mesh_path);
			}

			//若空间内无碰撞体清单则结束本空间
			if (!region_config.contains(collision_event::field_colliders) || !region_config[collision_event::field_colliders].is_array())
				continue;

			//逐个构建并配置碰撞体
			for (const auto& collider_config : region_config[collision_event::field_colliders])
			{
				//在目标空间内构建碰撞体
				optional<uint64_t> collider_ID = collider_build(region);
				//若碰撞体构建失败则跳过
				if (!collider_ID)
					continue;
				//应用碰撞体配置
				collider_config_apply(region, *collider_ID, collider_config);
			}
		}
	}

	//边界配置文件读取
	bool Collision_Proxy::boundary_config_read(const string& path, json& receiver) const
	{
		//边界配置文件路径检查
		if (!detail::path_check(path))
		{
			logger.warn("Collision_Proxy::边界配置路径不可读取({})", path);
			return false;
		}

		//边界配置文件原始字节
		vector<unsigned char> bytes;
		//读取错误码
		std::error_code error_info;
		//整文件读取（复用 EngineFoundation 的文件读取工具）
		if (!detail::file_read_whole(path, bytes, error_info))
		{
			logger.warn("Collision_Proxy::边界配置文件读取失败({}): {}", path, error_info.message());
			return false;
		}

		try
		{
			//字节转文本后解析边界配置内容
			string text(bytes.begin(), bytes.end());
			receiver = json::parse(text);
		}
		catch (const std::exception&)
		{
			logger.warn("Collision_Proxy::边界配置内容非法({})", path);
			return false;
		}

		//边界配置须为空间数组
		if (!receiver.is_array())
		{
			logger.warn("Collision_Proxy::边界配置须为空间数组({})", path);
			return false;
		}

		return true;
	}
}