#include "../局部命名空间使用.h"
//六域完整状态与核心模块类型
#include "渲染器内部状态.h"
//获取结果检查出口（含日志系统）
#include "src/render/Renderer/core/结果检查.h"
//OBJ 网格文件解析（第四百二十二轮；资产加载模块）
#include "src/render/Asset/资产加载.h"
//系统输入桥（原始输入载荷构造）
#include "Engine/EngineSystem/src/input/aggregator/系统输入桥.h"
//中转站协议（订阅者退出事件）
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
//std::nothrow
//std::isfinite（第一百七十一轮：材质 UV 变换的有限性校验）
//管线缓存文件读写（第一百零六轮）
//异步资产加载（第四百二十六轮；std::async 与轮询）
//glm 数学库（第五十二轮：光源空间视图投影矩阵）
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "渲染器内部工具.h"

namespace SilverEngine
{
	namespace
	{
		//UTF-8 字符串 → 文件系统路径（中文路径按 u8 解释；第一百零六轮）
		std::filesystem::path path_from_utf8(const std::string& text)
		{
			std::u8string u8(reinterpret_cast<const char8_t*>(text.data()), text.size());
			return std::filesystem::path(u8);
		}
	}

	//取门面自身

	//初始化（任一环节失败即逆序回退）

	//初始化阶段：系统层平台 / 实例 / 设备 / 表面
	bool renderer_init_platform(Renderer* owner, Device_State& state, Renderer_Config& effective)
	{
		//① 系统层平台：视频子系统与窗口（进程级唯一实例；本渲染器持有独立窗口对象）
		state.platform_window = platform_context().window_create(effective.width, effective.height,
			effective.title, effective.hidden);
		if (state.platform_window == nullptr)
		{
			logger.error("渲染器:: 平台初始化失败");
			owner->device().shutdown();
			return false;
		}
		//回填核心窄上下文的窗口引用（供其余域按每窗口状态工作）
		if (owner->device().core_context() != nullptr)
			owner->device().core_context()->platform_window = state.platform_window;
		//② 渲染层表面：实例扩展清单
		vector<const char*> instance_extensions;
		if (!state.surface.instance_extensions_get(instance_extensions))
		{
			logger.error("渲染器:: 实例扩展清单获取失败");
			owner->device().shutdown();
			return false;
		}
		//③ 设备：所有权模式（须先于实例创建；共享可复用进程级核心）
		state.device.share_mode_set(effective.device_shared);
		//④ 设备：实例与调试信使
		if (!state.device.build_instance(instance_extensions, effective.validation))
		{
			logger.error("渲染器:: 实例创建失败");
			owner->device().shutdown();
			return false;
		}
		//⑤ 表面：必须先于设备创建，供呈现队列族查询（窗口句柄来自平台窗口对象）
		if (!state.surface.build(state.device.instance_get(), state.platform_window->native_window()))
		{
			logger.error("渲染器:: 表面创建失败");
			owner->device().shutdown();
			return false;
		}
		//⑥ 设备：物理设备与逻辑设备
		if (!state.device.build_device(state.surface.get()))
		{
			logger.error("渲染器:: 逻辑设备创建失败");
			owner->device().shutdown();
			return false;
		}
		return true;
	}
}
