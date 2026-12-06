#include "平台窗口.h"
//输入聚合器完整定义（含 SDL3 类型；仅实现文件可见）
#include "Engine/EngineSystem/src/input/aggregator/输入聚合.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//SDL3 头（本层实现文件专用）
#include <SDL3/SDL.h>

namespace SilverEngine
{
	//构造（不创建任何 SDL 对象；输入聚合器随窗口构建建立）
	Platform_Window::Platform_Window(void)
	{
	}

	//析构
	Platform_Window::~Platform_Window(void)
	{
		//释放窗口与输入聚合器
		destroy();
	}

	//创建 SDL 窗口
	bool Platform_Window::build(uint32_t width, uint32_t height, const std::string& title, bool hidden)
	{
		//若窗口已创建则保持幂等
		if (window != nullptr)
			return true;
		/*
		窗口创建标志
		SDL_WINDOW_VULKAN 为 Vulkan 表面必需项；隐藏窗口再附加 SDL_WINDOW_HIDDEN
		（无头用例仍创建真实窗口与表面，只是不显示）。
		*/
		SDL_WindowFlags flags = SDL_WINDOW_VULKAN;
		//可见窗口允许用户拖拽调整尺寸（事件泵已置 resize 标志、帧链路会重建交换链）
		if (!hidden)
			flags |= SDL_WINDOW_RESIZABLE;
		//若需隐藏窗口
		if (hidden)
			flags |= SDL_WINDOW_HIDDEN;

		//创建窗口（标题按 UTF-8 传入，SDL3 直接接收 UTF-8 字符串）
		SDL_Window* created = SDL_CreateWindow(title.c_str(), static_cast<int>(width), static_cast<int>(height), flags);
		//若窗口创建失败
		if (created == nullptr)
		{
			logger.error("平台窗口:: 窗口创建失败：{}", SDL_GetError());
			return false;
		}
		window = created;

		//建立本窗口独立的输入聚合器并绑定窗口（文本输入启停需要窗口）
		input.reset(new(std::nothrow) Input_Aggregator());
		if (input != nullptr)
		{
			input->window_set(created);
			input->reset();
		}
		else
			logger.warn("平台窗口:: 输入聚合器分配失败（输入不可用）");

		logger.info("平台窗口:: 窗口已创建（{} × {}）", width, height);
		return true;
	}

	//销毁（幂等）
	void Platform_Window::destroy(void)
	{
		//输入聚合器先关闭文本输入并解绑窗口
		if (input != nullptr)
		{
			input->text_input_enable(false);
			//退出事件中转站，避免销毁后残留回调
			input->detach();
			input->window_set(nullptr);
			input->reset();
			input.reset();
		}
		//销毁 SDL 窗口
		if (window != nullptr)
		{
			SDL_DestroyWindow(static_cast<SDL_Window*>(window));
			window = nullptr;
		}
		//复位事件标志
		close_flag = false;
		resize_flag = false;
		minimize_flag = false;
	}

	//窗口是否有效
	bool Platform_Window::valid(void) const
	{
		return window != nullptr;
	}

	/*
	喂入单个 SDL 事件
	sdl_event 指向 SDL_Event（本头为 SDL-free，故以 const void* 传入）：
	事件先喂入本窗口的输入聚合器，再按类型更新本窗口的退出 / 尺寸 / 最小化标志。
	*/
	void Platform_Window::events_feed(const void* sdl_event)
	{
		//窗口未创建或事件为空则忽略
		if (window == nullptr || sdl_event == nullptr)
			return;
		const SDL_Event* event = static_cast<const SDL_Event*>(sdl_event);
		//事件喂入本窗口输入聚合器
		if (input != nullptr)
			input->event_feed(event);
		switch (event->type)
		{
		//若用户请求退出（Platform_Context 会向全部窗口投递）
		case SDL_EVENT_QUIT:
			close_flag = true;
			break;
		//若窗口管理器请求关闭本窗口
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			close_flag = true;
			break;
		//若窗口尺寸变化或像素尺寸变化（HiDPI 跨不同 DPI 显示器；仅置标志，交换链重建推迟到帧链路）
		case SDL_EVENT_WINDOW_RESIZED:
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			resize_flag = true;
			break;
		//若窗口被最小化
		case SDL_EVENT_WINDOW_MINIMIZED:
			minimize_flag = true;
			break;
		//若窗口从最小化恢复
		case SDL_EVENT_WINDOW_RESTORED:
			minimize_flag = false;
			break;
		default:
			break;
		}
	}

	//帧输入推进
	void Platform_Window::input_frame_advance(double dt)
	{
		//输入聚合器缺失则无快照可推进
		if (input == nullptr)
			return;
		//窗口客户区尺寸（UI 坐标与命中的基准）
		uint32_t width = 0;
		uint32_t height = 0;
		window_size_get(width, height);
		//按窗口尺寸与显示缩放锁存本帧快照
		input->frame_advance(dt, width, height, display_scale_get());
	}

	//设置原始帧文本模式
	void Platform_Window::input_raw_text_mode_set(bool enabled)
	{
		//输入聚合器缺失则忽略
		if (input == nullptr)
			return;
		input->raw_text_mode_set(enabled);
	}

	//当前帧输入快照
	const Input_Frame& Platform_Window::input_frame_get(void) const
	{
		//静态全零快照（未构建时返回）
		static const Input_Frame empty{};
		if (input == nullptr)
			return empty;
		return input->frame_get();
	}

	//输入聚合器
	Input_Aggregator* Platform_Window::input_aggregator(void)
	{
		return input.get();
	}

	//启用 / 关闭本窗口的平台文本输入
	void Platform_Window::text_input_enable(bool enabled)
	{
		//输入聚合器缺失则忽略
		if (input == nullptr)
			return;
		input->text_input_enable(enabled);
	}

	//取窗口客户区尺寸（像素）
	void Platform_Window::window_size_get(uint32_t& width_out, uint32_t& height_out) const
	{
		//窗口尺寸（SDL 以 int 返回，单位为像素）
		int width = 0;
		int height = 0;
		//若窗口已创建且像素尺寸查询成功
		if (window != nullptr && SDL_GetWindowSizeInPixels(static_cast<SDL_Window*>(window), &width, &height))
		{
			width_out = static_cast<uint32_t>(width);
			height_out = static_cast<uint32_t>(height);
			return;
		}
		//未创建或查询失败：回退 0×0（上层据此挂起，不重建 0 尺寸交换链）
		width_out = 0;
		height_out = 0;
	}

	//请求改变窗口客户区尺寸（像素）
	bool Platform_Window::window_size_set(uint32_t width, uint32_t height)
	{
		//前置：窗口必须已创建
		if (window == nullptr)
		{
			logger.error("平台窗口:: 窗口尚未创建，无法改变尺寸");
			return false;
		}
		//前置：宽高不得为零
		if (width == 0 || height == 0)
		{
			logger.warn("平台窗口:: 请求尺寸为零，忽略（K7）");
			return false;
		}

		//请求 SDL 改变窗口尺寸（SDL 以 int 接收，单位为像素）
		if (!SDL_SetWindowSize(static_cast<SDL_Window*>(window), static_cast<int>(width), static_cast<int>(height)))
		{
			logger.error("平台窗口:: 窗口尺寸设置失败：{}", SDL_GetError());
			return false;
		}
		//同步置「交换链待重建」标志（隐藏窗口下 SDL 不一定派发尺寸变化事件）
		resize_flag = true;
		return true;
	}

	//全屏切换
	bool Platform_Window::fullscreen_set(bool fullscreen)
	{
		//前置：窗口必须已创建
		if (window == nullptr)
		{
			logger.error("平台窗口:: 窗口尚未创建，无法切换全屏");
			return false;
		}
		//请求 SDL 切换全屏
		if (!SDL_SetWindowFullscreen(static_cast<SDL_Window*>(window), fullscreen))
		{
			logger.warn("平台窗口:: 全屏切换失败：{}", SDL_GetError());
			return false;
		}
		//全屏切换通常伴随客户区尺寸变化，显式置重建标志
		resize_flag = true;
		return true;
	}

	//当前是否处于全屏
	bool Platform_Window::fullscreen_get(void) const
	{
		//窗口未创建视为否
		if (window == nullptr)
			return false;
		//读取窗口标志
		return (SDL_GetWindowFlags(static_cast<SDL_Window*>(window)) & SDL_WINDOW_FULLSCREEN) != 0;
	}

	//窗口显示缩放比例（DPI）
	float Platform_Window::display_scale_get(void) const
	{
		//窗口未创建则按 1 处理
		if (window == nullptr)
			return 1.0f;
		//查询显示缩放（非正值防御为 1）
		float scale = SDL_GetWindowDisplayScale(static_cast<SDL_Window*>(window));
		return scale > 0.0f ? scale : 1.0f;
	}

	//窗口是否请求退出
	bool Platform_Window::close_requested(void) const
	{
		return close_flag;
	}

	//取走并清空「窗口尺寸已变化，交换链待重建」标志
	bool Platform_Window::resized_consume(void)
	{
		//取走标志
		bool resized = resize_flag;
		//清空标志（一次性消费，避免重复重建）
		resize_flag = false;
		return resized;
	}

	//窗口是否处于最小化（挂起）
	bool Platform_Window::minimized(void) const
	{
		return minimize_flag;
	}

	//获取原生窗口句柄
	void* Platform_Window::native_window(void) const
	{
		return window;
	}
}
