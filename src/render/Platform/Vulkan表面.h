#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
/*
Vulkan 头
本头属渲染层「实现细节」：只被本层 .cpp 与层内模块头包含，不进公共头，
故可以合法暴露 Vulkan 类型（层外仍看不到 —— 见 cmake/对外接口.cmake 的私有包含根）。
*/
#include <vulkan/vulkan.h>

//游戏引擎命名空间
namespace SilverEngine
{
	/*
	Vulkan 表面（渲染层保留的 C 类能力）
	只负责「实例扩展清单查询」与「VkSurfaceKHR 创建 / 销毁」：
	    窗口生命周期归系统层 Platform_Context，窗口句柄以 void* 不透明传入。
	生命周期：extensions_get → build → 使用 → destroy；destroy 幂等，析构兜底。
	*/
	class Vulkan_Surface
	{
	public:
		//构造（不创建任何 Vulkan 对象）
		Vulkan_Surface(void) = default;
		//析构（内部调用 destroy，保证资源不泄漏）
		~Vulkan_Surface(void);
		//不可拷贝、不可移动（持有 Vulkan 句柄）
		Vulkan_Surface(const Vulkan_Surface&) = delete;
		Vulkan_Surface& operator=(const Vulkan_Surface&) = delete;

		//组装实例所需扩展清单（内部调 SDL_Vulkan_GetInstanceExtensions；返回是否成功）
		bool instance_extensions_get(std::vector<const char*>& extensions_out) const;
		//创建 VkSurfaceKHR（必须在 VkInstance 创建之后调用；native_window 为系统层窗口句柄）
		bool build(VkInstance instance, void* native_window);
		//销毁表面（幂等）
		void destroy(void);
		//获取表面句柄
		VkSurfaceKHR get(void) const;
		//表面是否已创建
		bool valid(void) const;
	private:
		//表面句柄
		VkSurfaceKHR surface = VK_NULL_HANDLE;
		//实例句柄（销毁表面时必需；由 build 记录）
		VkInstance instance = VK_NULL_HANDLE;
	};
}
