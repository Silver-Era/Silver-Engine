#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//平台窗口（完整定义见 平台窗口.h；本头只前置声明）
	class Platform_Window;

	/*
	平台上下文（系统层进程级唯一实例）
	持有 SDL3 视频子系统与窗口注册表：每个渲染器经 window_create 取得自己的 Platform_Window，
	窗口的输入聚合器、退出 / 尺寸变化 / 最小化标志与文本输入状态均归属该窗口对象。
	本头保持零 SDL / Vulkan 类型：SDL 类型只出现在实现文件。
	生命周期：window_create → 使用 → window_destroy；视频子系统按窗口注册表引用计数启停，析构兜底。
	事件泵只按窗口路由事件，不做任何 Vulkan 操作。
	*/
	class Platform_Context
	{
	public:
		//构造（不创建任何 SDL 对象）
		Platform_Context(void);
		//析构（销毁全部窗口并退出视频子系统）
		~Platform_Context(void);
		//不可拷贝、不可移动（持有 SDL 句柄）
		Platform_Context(const Platform_Context&) = delete;
		Platform_Context& operator=(const Platform_Context&) = delete;

		/*
		创建窗口（首次调用时初始化 SDL 视频子系统；失败返回 nullptr）
		返回的窗口归本上下文所有，须用 window_destroy 归还。
		*/
		Platform_Window* window_create(uint32_t width, uint32_t height, const std::string& title, bool hidden);
		//销毁并移除指定窗口（空指针或未知窗口忽略；注册表为空时退出视频子系统）
		void window_destroy(Platform_Window* window);
		//轮询 SDL 事件并按所属窗口路由（QUIT 视为全部窗口关闭；无法匹配的事件忽略）
		void events_pump(void);
		//是否至少存在一个窗口
		bool valid(void) const;

	private:
		//已创建窗口（每个渲染器一个；各自持有独立输入聚合器与交换链）
		std::vector<std::unique_ptr<Platform_Window>> windows;
		//视频子系统是否已初始化
		bool video_initialized = false;
	};

	//进程级唯一实例（所有权在系统层）
	Platform_Context& platform_context(void);
}
