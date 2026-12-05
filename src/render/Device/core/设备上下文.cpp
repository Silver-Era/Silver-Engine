#include "../局部命名空间使用.h"
#include "校验层配置.h"
//进程级共享的公共入口声明
#include "Engine/EngineRenderer/src/render/Renderer/渲染设备.h"
//获取结果检查出口（含日志系统）
#include "src/render/Renderer/core/结果检查.h"
#include <atomic>
#include <mutex>
#include <string>

namespace SilverEngine
{
	namespace
	{
		//进程级共享核心的互斥量
		std::mutex shared_mutex;
		//进程级共享核心（钉住期间或无其他持有者时回收）
		std::shared_ptr<Device_Core> shared_core;
		//钉住计数（测试套件 / 宿主显式保持设备存活）
		uint32_t shared_pin_count = 0;
		//设备核心创建次数（共享与独占合计；用于验证共享是否生效）
		std::atomic<uint32_t> shared_create_count{ 0 };

		/*
		回收空闲的共享核心
		仅当无人钉住、且注册表是唯一持有者时释放（释放即销毁 Vulkan 对象）。
		*/
		void shared_release_if_idle(void)
		{
			//若仍有钉住或仍有其他持有者
			if (shared_pin_count != 0 || shared_core == nullptr || shared_core.use_count() > 1)
				return;
			//释放唯一引用（触发 Device_Core 析构）
			shared_core.reset();
		}
	}

	//钉住进程级共享设备（无渲染器持有时保持其存活）
	bool device_shared_pin(void)
	{
		std::lock_guard<std::mutex> guard(shared_mutex);
		++shared_pin_count;
		return true;
	}

	//释放进程级共享设备的钉住
	void device_shared_unpin(void)
	{
		std::lock_guard<std::mutex> guard(shared_mutex);
		//若存在钉住则归还一次
		if (shared_pin_count > 0)
			--shared_pin_count;
		shared_release_if_idle();
	}

	//设备核心创建次数
	uint32_t device_shared_create_count(void)
	{
		return shared_create_count.load();
	}

	//析构（释放已创建的核心）
	Device_Context::~Device_Context(void)
	{
		destroy();
	}

	//设置所有权模式
	void Device_Context::share_mode_set(bool shared_mode)
	{
		this->shared_mode = shared_mode;
	}

	//当前是否为共享模式
	bool Device_Context::share_mode_get(void) const
	{
		return shared_mode;
	}

	//构建实例
	bool Device_Context::build_instance(const std::vector<const char*>& instance_extensions, bool enable_validation)
	{
		//若请求共享模式
		if (shared_mode)
		{
			std::lock_guard<std::mutex> guard(shared_mutex);
			//若已有核心但与本次请求不兼容
			if (shared_core != nullptr && !shared_core->compatible(instance_extensions, enable_validation))
			{
				logger.warn("设备上下文:: 进程级共享核心与本次请求不兼容，退回实例级独占");
				shared_mode = false;
			}
			//否则复用（必要时创建）
			else
			{
				//若尚无共享核心
				if (shared_core == nullptr)
				{
					//新建核心
					std::shared_ptr<Device_Core> created(new(std::nothrow) Device_Core());
					//若核心分配失败
					if (created == nullptr)
					{
						logger.error("设备上下文:: 设备核心分配失败");
						return false;
					}
					//若实例创建失败
					if (!created->build_instance(instance_extensions, enable_validation))
						return false;
					//登记进程级共享核心并计数
					shared_core = created;
					++shared_create_count;
				}
				//取得共享核心引用
				core = shared_core;
				return true;
			}
		}

		//独占模式：新建独立核心
		core.reset(new(std::nothrow) Device_Core());
		//若核心分配失败
		if (core == nullptr)
		{
			logger.error("设备上下文:: 设备核心分配失败");
			return false;
		}
		//若实例创建失败
		if (!core->build_instance(instance_extensions, enable_validation))
			return false;
		++shared_create_count;
		return true;
	}

	//构建设备
	bool Device_Context::build_device(VkSurfaceKHR surface)
	{
		//若尚未构建实例
		if (core == nullptr)
		{
			logger.error("设备上下文:: 尚未构建实例，无法创建设备");
			return false;
		}
		//若核心已建立逻辑设备（共享复用）
		if (core->device_ready())
		{
			//若既有呈现队列族无法呈现到本次表面
			if (!core->surface_present_supported(surface))
			{
				logger.error("设备上下文:: 进程级共享设备无法呈现到本次窗口表面（宿主应改用实例级独占模式）");
				return false;
			}
			return true;
		}
		//首次建立逻辑设备
		return core->build_device(surface);
	}

	//销毁（释放对核心的引用）
	void Device_Context::destroy(void)
	{
		//释放本上下文持有的核心引用
		core.reset();
		//若为共享模式则尝试回收空闲核心
		if (shared_mode)
		{
			std::lock_guard<std::mutex> guard(shared_mutex);
			shared_release_if_idle();
		}
	}

	//是否已构建完成
	bool Device_Context::valid(void) const
	{
		return core != nullptr && core->valid();
	}

	//获取实例句柄
	VkInstance Device_Context::instance_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->instance_get();
	}

	//获取物理设备句柄
	VkPhysicalDevice Device_Context::physical_device_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->physical_device_get();
	}

	//获取逻辑设备句柄
	VkDevice Device_Context::device_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->device_get();
	}

	//获取图形队列族索引
	uint32_t Device_Context::graphics_family_get(void) const
	{
		return core == nullptr ? 0 : core->graphics_family_get();
	}

	//获取图形队列
	VkQueue Device_Context::graphics_queue_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->graphics_queue_get();
	}

	//获取呈现队列族索引
	uint32_t Device_Context::present_family_get(void) const
	{
		return core == nullptr ? 0 : core->present_family_get();
	}

	//获取呈现队列
	VkQueue Device_Context::present_queue_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->present_queue_get();
	}

	//获取校验层是否已启用
	bool Device_Context::validation_get(void) const
	{
		return core != nullptr && core->validation_get();
	}

	//获取采样器各向异性特性是否已启用
	bool Device_Context::anisotropy_enabled_get(void) const
	{
		return core != nullptr && core->anisotropy_enabled_get();
	}

	//获取采样器最大各向异性倍数
	float Device_Context::max_anisotropy_get(void) const
	{
		return core == nullptr ? 1.0f : core->max_anisotropy_get();
	}

	//获取采样器最大 LOD 偏置绝对值
	float Device_Context::max_sampler_lod_bias_get(void) const
	{
		return core == nullptr ? 0.0f : core->max_sampler_lod_bias_get();
	}

	//以外部字节数据重建设备级管线缓存
	bool Device_Context::pipeline_cache_ensure(const void* data, std::size_t size)
	{
		return core != nullptr && core->pipeline_cache_ensure(data, size);
	}

	//获取设备级管线缓存句柄
	VkPipelineCache Device_Context::pipeline_cache_get(void) const
	{
		return core == nullptr ? VK_NULL_HANDLE : core->pipeline_cache_get();
	}
}
