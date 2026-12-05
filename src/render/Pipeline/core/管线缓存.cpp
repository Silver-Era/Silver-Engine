#include "../局部命名空间使用.h"
//获取结果检查出口（含日志系统）
#include "src/render/Renderer/core/结果检查.h"

namespace SilverEngine
{
	bool Pipeline_Context::cache_get(std::vector<uint8_t>& bytes_out) const
	{
		//出参先清空
		bytes_out.clear();
		//前置：缓存与设备必须就绪
		if (device == VK_NULL_HANDLE || pipeline_cache == VK_NULL_HANDLE)
			return false;
		//先取所需字节数
		std::size_t size = 0;
		if (!vk_result_check(vkGetPipelineCacheData(device, pipeline_cache, &size, nullptr), "vkGetPipelineCacheData（长度）"))
			return false;
		//空缓存无可保存内容
		if (size == 0)
			return false;
		//取回内容
		bytes_out.resize(size);
		if (!vk_result_check(vkGetPipelineCacheData(device, pipeline_cache, &size, bytes_out.data()), "vkGetPipelineCacheData"))
		{
			bytes_out.clear();
			return false;
		}
		//按实际长度收敛
		bytes_out.resize(size);
		return true;
	}
}
