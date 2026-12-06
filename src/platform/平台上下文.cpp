#include "平台上下文.h"
//平台窗口完整定义
#include "平台窗口.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//SDL3 头（本层实现文件专用）
#include <SDL3/SDL.h>

namespace SilverEngine
{
	namespace
	{
		/*
		取事件所属窗口编号
		SDL3 的事件联合体没有公共 windowID 字段，故按类型读取对应子结构的 windowID；
		SDL_EVENT_WINDOW_* 连续区间直接取 event.window；无窗口归属的事件返回 0（随后忽略）。
		*/
		SDL_WindowID event_window_id(const SDL_Event& event)
		{
			//窗口事件（含焦点、尺寸、最小化、关闭请求等）使用同一结构
			if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST)
				return event.window.windowID;
			switch (event.type)
			{
			//键盘事件
			case SDL_EVENT_KEY_DOWN:
			case SDL_EVENT_KEY_UP:
				return event.key.windowID;
			//文本编辑 / 预编辑与 IME 候选
			case SDL_EVENT_TEXT_EDITING:
			case SDL_EVENT_TEXT_EDITING_CANDIDATES:
				return event.edit.windowID;
			//文本提交
			case SDL_EVENT_TEXT_INPUT:
				return event.text.windowID;
			//指针移动
			case SDL_EVENT_MOUSE_MOTION:
				return event.motion.windowID;
			//鼠标按键
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			case SDL_EVENT_MOUSE_BUTTON_UP:
				return event.button.windowID;
			//滚轮
			case SDL_EVENT_MOUSE_WHEEL:
				return event.wheel.windowID;
			default:
				return 0;
			}
		}
	}

	//构造（不创建任何 SDL 对象）
	Platform_Context::Platform_Context(void)
	{
	}

	//析构
	Platform_Context::~Platform_Context(void)
	{
		//销毁全部窗口（每个窗口析构时自行关闭文本输入并销毁 SDL 窗口）
		windows.clear();
		//若视频子系统仍初始化则退出
		if (video_initialized)
		{
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			video_initialized = false;
		}
	}

	//创建窗口
	Platform_Window* Platform_Context::window_create(uint32_t width, uint32_t height, const std::string& title, bool hidden)
	{
		/*
		关于 SDL_SetMainReady
		本层是静态库、不接管入口点（不使用 SDL_main）。SDL 仅在 SDL_MAIN_NEEDED
		平台（如 GDK）下要求初始化前调用 SDL_SetMainReady；Windows 属
		SDL_MAIN_AVAILABLE，SDL_MainIsReady 默认为真，故此处无需调用，也避免
		引入 SDL_main.h（其会把 main 重定义为 SDL_main）。K18 由此实测确认。
		*/
		//若视频子系统尚未初始化则初始化（SDL3 子系统按引用计数，必须与 SDL_QuitSubSystem 成对）
		if (!video_initialized)
		{
			if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
			{
				logger.error("平台上下文:: SDL 视频子系统初始化失败：{}", SDL_GetError());
				return nullptr;
			}
			video_initialized = true;
		}

		//创建窗口对象
		std::unique_ptr<Platform_Window> window(new(std::nothrow) Platform_Window());
		//若窗口对象分配失败
		if (window == nullptr)
		{
			logger.error("平台上下文:: 窗口对象分配失败");
			return nullptr;
		}
		//构建 SDL 窗口
		if (!window->build(width, height, title, hidden))
		{
			logger.error("平台上下文:: 窗口构建失败");
			return nullptr;
		}
		//登记窗口并返回其地址
		windows.push_back(std::move(window));
		return windows.back().get();
	}

	//销毁并移除指定窗口
	void Platform_Context::window_destroy(Platform_Window* window)
	{
		//空指针忽略
		if (window == nullptr)
			return;
		//查找窗口记录
		auto it = std::find_if(windows.begin(), windows.end(),
			[window](const std::unique_ptr<Platform_Window>& item) { return item.get() == window; });
		//未知窗口忽略
		if (it == windows.end())
			return;
		//销毁窗口（关闭文本输入并销毁 SDL 窗口）
		(*it)->destroy();
		windows.erase(it);
		//若已无窗口则退出视频子系统（与首次创建时的初始化成对）
		if (windows.empty() && video_initialized)
		{
			logger.debug("平台上下文:: 退出 SDL 视频子系统");
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
			video_initialized = false;
		}
	}

	/*
	轮询 SDL 事件
	逐个取出事件队列，按事件所属窗口路由给对应 Platform_Window；不广播、不做任何 Vulkan 操作：
	交换链重建与最小化挂起由上层帧链统一决策。
	*/
	void Platform_Context::events_pump(void)
	{
		//事件对象（循环复用）
		SDL_Event event;
		//持续取出队列中的全部事件
		while (SDL_PollEvent(&event))
		{
			//若用户请求退出：全部窗口视为关闭
			if (event.type == SDL_EVENT_QUIT)
			{
				for (auto& window : windows)
					if (window != nullptr)
						window->events_feed(&event);
				continue;
			}
			//取事件所属窗口编号
			const SDL_WindowID id = event_window_id(event);
			//无窗口归属的事件忽略
			if (id == 0)
				continue;
			//解析窗口句柄（已销毁的窗口返回空）
			SDL_Window* raw = SDL_GetWindowFromID(id);
			if (raw == nullptr)
				continue;
			//只投递给所属窗口
			for (auto& window : windows)
			{
				if (window != nullptr && window->native_window() == raw)
				{
					window->events_feed(&event);
					break;
				}
			}
		}
	}

	//是否至少存在一个窗口
	bool Platform_Context::valid(void) const
	{
		return !windows.empty();
	}

	//进程级唯一实例
	Platform_Context& platform_context(void)
	{
		//函数内静态保证进程内唯一（首次调用时构造）
		static Platform_Context instance;
		return instance;
	}
}
