#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
/*
Vulkan 头
本头属本层「实现细节」：只被本层 .cpp 与层内模块头包含，不进公共头，
故可以合法暴露 Vulkan 类型（层外仍看不到 —— 见 cmake/对外接口.cmake 的私有包含根）。
*/
#include <vulkan/vulkan.h>
#include <memory>

//设备核心（可被多个上下文共享的 Vulkan 对象集合）
#include "core/设备核心.h"

//游戏引擎命名空间
namespace SilverEngine
{
	/*
	设备上下文
	对外的设备句柄门面：持有一个 Device_Core 的强引用，并把全部查询转发给它。
	两种所有权：
	  ① 共享模式：从进程级共享核心取得引用（同一进程内所有共享上下文共用一套实例 / 设备 / 队列）；
	  ② 独占模式：自行创建并持有独立核心（与引入共享机制前的行为一致）。
	构建仍为两段：build_instance →（表面就绪后）build_device；destroy 幂等，析构兜底。
	*/
	class Device_Context
	{
	public:
		//构造（不创建任何 Vulkan 对象）
		Device_Context(void) = default;
		//析构（内部调用 destroy，保证引用不泄漏）
		~Device_Context(void);
		//不可拷贝、不可移动（持有 Vulkan 句柄与队列）
		Device_Context(const Device_Context&) = delete;
		Device_Context& operator=(const Device_Context&) = delete;

		/*
		所有权模式（须在 build_instance 之前设置）
		shared_mode = true（默认）：进程级共享；为假时本上下文独占一套设备（实例级隔离）。
		*/
		void share_mode_set(bool shared_mode);
		//当前是否为共享模式
		bool share_mode_get(void) const;

		/*
		构建实例（第一段）
		instance_extensions：实例所需扩展清单（自 Phase 4 起由平台模块提供表面扩展）。
		enable_validation：是否请求校验层。仅 Debug 有效；Release 由调用方强制传假。
		共享模式下与进程级核心兼容时直接复用，不重复创建实例。
		*/
		bool build_instance(const std::vector<const char*>& instance_extensions, bool enable_validation);
		/*
		构建设备（第二段）
		surface：已创建的窗口表面。共享模式下校验既有呈现队列族对该表面的支持后直接复用。
		*/
		bool build_device(VkSurfaceKHR surface);
		//销毁（幂等；释放本上下文对核心的引用）
		void destroy(void);
		//是否已构建完成（实例与逻辑设备均已建立）
		bool valid(void) const;

		//获取实例句柄
		VkInstance instance_get(void) const;
		//获取物理设备句柄
		VkPhysicalDevice physical_device_get(void) const;
		//获取逻辑设备句柄
		VkDevice device_get(void) const;
		//获取图形队列族索引
		uint32_t graphics_family_get(void) const;
		//获取图形队列
		VkQueue graphics_queue_get(void) const;
		//获取呈现队列族索引
		uint32_t present_family_get(void) const;
		//获取呈现队列
		VkQueue present_queue_get(void) const;
		//获取校验层是否已启用
		bool validation_get(void) const;
		//获取采样器各向异性特性是否已启用（设备创建时按支持情况开启）
		bool anisotropy_enabled_get(void) const;
		//获取采样器最大各向异性倍数（设备上限；未启用该特性时为 1）
		float max_anisotropy_get(void) const;
		//获取采样器最大 LOD 偏置绝对值（设备上限；第九十七轮）
		float max_sampler_lod_bias_get(void) const;
		//以外部字节数据重建设备级管线缓存（须在创建任何图形管线之前调用）
		bool pipeline_cache_ensure(const void* data, std::size_t size);
		//获取设备级管线缓存句柄（同设备上的渲染器共用）
		VkPipelineCache pipeline_cache_get(void) const;
	private:
		//共享模式
		bool shared_mode = true;
		//设备核心强引用（空 = 尚未构建）
		std::shared_ptr<Device_Core> core;
	};
}
