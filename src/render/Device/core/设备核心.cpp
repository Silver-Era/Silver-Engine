#include "../局部命名空间使用.h"
#include "校验层配置.h"
//获取结果检查出口（含日志系统）
#include "src/render/Renderer/core/结果检查.h"

namespace SilverEngine
{
	//析构
	Device_Core::~Device_Core(void)
	{
		//释放已创建的 Vulkan 对象
		destroy();
	}

	//销毁
	void Device_Core::destroy(void)
	{
		//若管线缓存已创建（须先于逻辑设备销毁）
		if (pipeline_cache != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			logger.debug("设备核心:: 销毁管线缓存");
			vkDestroyPipelineCache(device, pipeline_cache, nullptr);
		}
		pipeline_cache = VK_NULL_HANDLE;
		//若逻辑设备已创建
		if (device != VK_NULL_HANDLE)
		{
			logger.debug("设备核心:: 销毁逻辑设备");
			vkDestroyDevice(device, nullptr);
			//清除逻辑设备及其队列记录
			device = VK_NULL_HANDLE;
			graphics_queue = VK_NULL_HANDLE;
			graphics_family = 0;
			present_queue = VK_NULL_HANDLE;
			present_family = 0;
		}
		//若调试信使已创建
		if (debug_messenger != VK_NULL_HANDLE)
		{
			logger.debug("设备核心:: 销毁调试信使");
			debug_messenger_destroy(instance, debug_messenger);
			debug_messenger = VK_NULL_HANDLE;
		}
		//若实例已创建
		if (instance != VK_NULL_HANDLE)
		{
			logger.debug("设备核心:: 销毁实例");
			vkDestroyInstance(instance, nullptr);
			instance = VK_NULL_HANDLE;
		}

		//清除物理设备记录
		physical_device = VK_NULL_HANDLE;
		//清除校验层记录
		validation_enabled = false;
		//清除采样器各向异性特性记录（R-DEV-04：destroy 须复位全部派生标志）
		anisotropy_enabled = false;
		//复位采样器最大各向异性倍数
		max_sampler_anisotropy = 1.0f;
		//复位采样器最大 LOD 偏置
		max_sampler_lod_bias = 0.0f;
		//清空实例扩展记录
		instance_extensions.clear();
	}

	//是否已构建完成
	bool Device_Core::valid(void) const
	{
		return instance != VK_NULL_HANDLE
			&& device != VK_NULL_HANDLE;
	}

	//逻辑设备是否已建立
	bool Device_Core::device_ready(void) const
	{
		return device != VK_NULL_HANDLE;
	}

	//共享复用前的兼容性校验
	bool Device_Core::compatible(const std::vector<const char*>& requested_extensions, bool enable_validation) const
	{
		//实例未建立则不可复用
		if (instance == VK_NULL_HANDLE)
			return false;
		//校验层生效结果须一致（请求开启但运行时缺层时按关闭折算）
		bool requested_validation = enable_validation && validation_layer_available();
		if (requested_validation != validation_enabled)
			return false;
		//调用方要求的实例扩展须已全部启用
		for (const char* requested : requested_extensions)
		{
			//若该扩展名缺失
			bool found = false;
			for (const std::string& existing : instance_extensions)
			{
				//名称一致即命中
				if (existing == requested)
				{
					found = true;
					break;
				}
			}
			//任一缺失即不兼容
			if (!found)
				return false;
		}
		return true;
	}

	//既有逻辑设备的呈现队列族是否支持指定表面
	bool Device_Core::surface_present_supported(VkSurfaceKHR surface) const
	{
		//前置：设备与表面均须就绪
		if (device == VK_NULL_HANDLE || surface == VK_NULL_HANDLE)
			return false;
		//该族是否支持呈现到表面
		VkBool32 supported = VK_FALSE;
		//若查询失败则视为不支持
		if (!vk_result_check(vkGetPhysicalDeviceSurfaceSupportKHR(physical_device, present_family, surface, &supported),
			"vkGetPhysicalDeviceSurfaceSupportKHR"))
			return false;
		return supported == VK_TRUE;
	}

	//获取实例句柄
	VkInstance Device_Core::instance_get(void) const
	{
		return instance;
	}

	//获取物理设备句柄
	VkPhysicalDevice Device_Core::physical_device_get(void) const
	{
		return physical_device;
	}

	//获取逻辑设备句柄
	VkDevice Device_Core::device_get(void) const
	{
		return device;
	}

	//获取图形队列族索引
	uint32_t Device_Core::graphics_family_get(void) const
	{
		return graphics_family;
	}

	//获取图形队列
	VkQueue Device_Core::graphics_queue_get(void) const
	{
		return graphics_queue;
	}

	//获取呈现队列族索引
	uint32_t Device_Core::present_family_get(void) const
	{
		return present_family;
	}

	//获取呈现队列
	VkQueue Device_Core::present_queue_get(void) const
	{
		return present_queue;
	}

	//获取校验层是否已启用
	bool Device_Core::validation_get(void) const
	{
		return validation_enabled;
	}

	//获取采样器各向异性特性是否已启用
	bool Device_Core::anisotropy_enabled_get(void) const
	{
		return anisotropy_enabled;
	}

	//获取采样器最大各向异性倍数（设备上限）
	float Device_Core::max_anisotropy_get(void) const
	{
		return max_sampler_anisotropy;
	}

	//获取采样器最大 LOD 偏置绝对值（设备上限）
	float Device_Core::max_sampler_lod_bias_get(void) const
	{
		return max_sampler_lod_bias;
	}

	//获取创建实例时启用的扩展名清单
	const std::vector<std::string>& Device_Core::instance_extensions_get(void) const
	{
		return instance_extensions;
	}

	//以外部字节数据重建设备级管线缓存
	bool Device_Core::pipeline_cache_ensure(const void* data, std::size_t size)
	{
		//前置：逻辑设备必须就绪
		if (device == VK_NULL_HANDLE)
		{
			logger.error("设备核心:: 建立管线缓存时逻辑设备为空");
			return false;
		}
		//销毁旧缓存（调用方须保证此刻尚无图形管线依赖它）
		if (pipeline_cache != VK_NULL_HANDLE)
		{
			vkDestroyPipelineCache(device, pipeline_cache, nullptr);
			pipeline_cache = VK_NULL_HANDLE;
		}
		//以外部数据建立缓存
		VkPipelineCacheCreateInfo cache_info{};
		cache_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
		cache_info.initialDataSize = (data != nullptr && size != 0) ? size : 0;
		cache_info.pInitialData = cache_info.initialDataSize != 0 ? data : nullptr;
		if (!vk_result_check(vkCreatePipelineCache(device, &cache_info, nullptr, &pipeline_cache),
			"vkCreatePipelineCache（设备级）"))
		{
			//失败时重建空缓存，保证后续管线创建仍可用
			cache_info.initialDataSize = 0;
			cache_info.pInitialData = nullptr;
			vk_result_check(vkCreatePipelineCache(device, &cache_info, nullptr, &pipeline_cache),
				"vkCreatePipelineCache（设备级空）");
			return false;
		}
		//记录载入来源（仅日志）
		if (size != 0)
			logger.info("设备核心:: 管线缓存已载入（{} 字节）", static_cast<uint32_t>(size));
		return true;
	}

	//获取管线缓存句柄
	VkPipelineCache Device_Core::pipeline_cache_get(void) const
	{
		return pipeline_cache;
	}
}
