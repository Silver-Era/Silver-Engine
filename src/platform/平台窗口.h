#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//帧输入快照（SDL-free）
#include "Engine/EngineSystem/src/input/aggregator/输入快照.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//输入聚合器（完整定义见公共扩展头 输入聚合.h，含 SDL3 类型；本头只前置声明）
	class Input_Aggregator;

	/*
	平台窗口（系统层每窗口独立状态）
	每个对象持有自己的 SDL 窗口、输入聚合器，以及退出 / 尺寸变化 / 最小化标志。
	本头保持零 SDL：SDL 窗口以 void* 不透明持有，SDL 事件以 const void* 传入，
	SDL 类型只在实现文件出现。
	生命周期：由 Platform_Context::window_create 创建并 build，由 window_destroy 销毁；
	build / destroy 幂等，析构兜底。
	*/
	class Platform_Window
	{
	public:
		//构造（不创建任何 SDL 对象）
		Platform_Window(void);
		//析构（内部调用 destroy，保证资源不泄漏）
		~Platform_Window(void);
		//不可拷贝、不可移动（持有 SDL 句柄）
		Platform_Window(const Platform_Window&) = delete;
		Platform_Window& operator=(const Platform_Window&) = delete;

		//创建 SDL 窗口（视频子系统须由 Platform_Context 先行初始化；hidden 为真 → 附加 SDL_WINDOW_HIDDEN）
		bool build(uint32_t width, uint32_t height, const std::string& title, bool hidden);
		//销毁窗口与输入聚合器绑定（幂等）
		void destroy(void);
		//窗口是否有效
		bool valid(void) const;

		//喂入单个 SDL 事件（sdl_event 指向 SDL_Event；本头保持 SDL-free）
		void events_feed(const void* sdl_event);

		//帧输入推进：取本窗口尺寸 / 显示缩放后锁存本帧快照
		void input_frame_advance(double dt);
		//设置原始帧文本模式（UI 文本框获焦时挂起系统侧键位映射）
		void input_raw_text_mode_set(bool enabled);
		//当前帧输入快照（未构建时返回全零快照）
		const Input_Frame& input_frame_get(void) const;
		//输入聚合器（公共扩展访问；完整类型见 输入聚合.h）
		Input_Aggregator* input_aggregator(void);
		//启用 / 关闭本窗口的平台文本输入
		void text_input_enable(bool enabled);

		//取窗口客户区尺寸（像素；查询失败为零）
		void window_size_get(uint32_t& width_out, uint32_t& height_out) const;
		//请求改变窗口客户区尺寸（像素；成功即置「交换链待重建」标志）
		bool window_size_set(uint32_t width, uint32_t height);
		//全屏切换（成功即置「交换链待重建」标志）
		bool fullscreen_set(bool fullscreen);
		//当前是否处于全屏
		bool fullscreen_get(void) const;
		//窗口显示缩放比例（DPI；查询失败时为 1）
		float display_scale_get(void) const;

		//窗口是否请求退出
		bool close_requested(void) const;
		//取走并清空「窗口尺寸已变化，交换链待重建」标志
		bool resized_consume(void);
		//窗口是否处于最小化（挂起）
		bool minimized(void) const;

		//原生窗口句柄（不透明；供渲染层创建 Vulkan 表面）
		void* native_window(void) const;

	private:
		//输入聚合器（SDL 类型仅实现文件可见）
		std::unique_ptr<Input_Aggregator> input;
		//SDL 窗口（不透明）
		void* window = nullptr;
		//退出标志
		bool close_flag = false;
		//交换链待重建标志
		bool resize_flag = false;
		//窗口最小化（挂起）标志
		bool minimize_flag = false;
	};
}
