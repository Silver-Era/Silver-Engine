#include "../Vulkan表面.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
/*
SDL3 头
表面创建依赖 SDL3 的 Vulkan 接口；必须排在 vulkan.h 之后：
vulkan.h 会定义 VULKAN_CORE_H_，令 SDL_vulkan.h 跳过其自带的 Vulkan 句柄 typedef，
避免 VkSurfaceKHR 被重复定义。
*/
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

//游戏引擎命名空间
namespace SilverEngine
{
	//析构
	Vulkan_Surface::~Vulkan_Surface(void)
	{
		//释放已创建的表面
		destroy();
	}

	//组装实例所需扩展清单
	bool Vulkan_Surface::instance_extensions_get(std::vector<const char*>& extensions_out) const
	{
		//清空输出（使调用可重复）
		extensions_out.clear();

		/*
		查询 SDL 要求的实例扩展
		SDL3 该接口不再带窗口参数、也没有 names 出参，而是直接返回扩展名数组；
		失败时返回空指针并用 SDL_GetError 给出原因（K14）。
		*/
		Uint32 count = 0;
		//一次调用同时取得扩展名数组与数量
		const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
		//若查询失败
		if (names == nullptr)
		{
			logger.error("Vulkan 表面:: 查询实例扩展失败：{}", SDL_GetError());
			return false;
		}
		//若扩展数量为 0（异常：至少应含 VK_KHR_surface）
		if (count == 0)
		{
			logger.warn("Vulkan 表面:: SDL 未返回任何实例扩展");
			return true;
		}

		//填充输出（保序拷贝 SDL 返回的扩展名）
		extensions_out.reserve(count);
		for (Uint32 index = 0; index < count; ++index)
			extensions_out.push_back(names[index]);

		return true;
	}

	//创建 VkSurfaceKHR
	bool Vulkan_Surface::build(VkInstance instance, void* native_window)
	{
		//若窗口句柄为空（无窗口无法建表面）
		if (native_window == nullptr)
		{
			logger.error("Vulkan 表面:: 表面创建失败，窗口尚未创建");
			return false;
		}
		//若表面已存在
		if (surface != VK_NULL_HANDLE)
		{
			logger.warn("Vulkan 表面:: 表面已存在，跳过重复创建");
			return true;
		}

		//记录实例句柄（销毁表面需要它）
		this->instance = instance;

		//创建表面（SDL3 保留 allocator 参数，传空用系统默认分配器；K15）
		if (!SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(native_window), instance, nullptr, &surface))
		{
			logger.error("Vulkan 表面:: 表面创建失败：{}", SDL_GetError());
			//创建失败时清空实例记录，避免后续误销毁
			this->instance = VK_NULL_HANDLE;
			return false;
		}

		logger.info("Vulkan 表面:: 表面已创建");
		return true;
	}

	//销毁表面
	void Vulkan_Surface::destroy(void)
	{
		//若表面已创建
		if (surface != VK_NULL_HANDLE)
		{
			logger.debug("Vulkan 表面:: 销毁表面");
			//销毁表面需要创建时的实例句柄
			vkDestroySurfaceKHR(instance, surface, nullptr);
			surface = VK_NULL_HANDLE;
		}
		//清除实例记录
		instance = VK_NULL_HANDLE;
	}

	//获取表面句柄
	VkSurfaceKHR Vulkan_Surface::get(void) const
	{
		return surface;
	}

	//表面是否已创建
	bool Vulkan_Surface::valid(void) const
	{
		return surface != VK_NULL_HANDLE;
	}
}
