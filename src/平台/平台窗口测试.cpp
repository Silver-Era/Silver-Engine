/*
平台窗口测试（L1，无 Vulkan）
覆盖：Platform_Context 创建 / 销毁窗口、每窗口独立原生句柄、尺寸查询与帧输入推进。
无可用视频子系统时自动跳过，避免无桌面环境误报。
*/
#include <gtest/gtest.h>

//平台上下文与平台窗口
#include "Engine/EngineSystem/src/platform/平台上下文.h"
#include "Engine/EngineSystem/src/platform/平台窗口.h"
//帧输入快照完整类型
#include "Engine/EngineSystem/src/input/aggregator/输入快照.h"
//输入聚合器（SDL 事件类型）与中立键位查询
#include "Engine/EngineSystem/src/input/aggregator/输入聚合.h"
#include "Engine/EngineSystem/src/input/aggregator/输入查询.h"

//游戏引擎命名空间
using namespace SilverEngine;

//创建查询销毁：窗口有效、原生句柄非空、尺寸为正
TEST(Platform_Window_Test, 创建窗口后可查询尺寸并销毁)
{
	Platform_Window* window = platform_context().window_create(320, 180, "平台窗口测试", true);
	//无视频子系统（无桌面）时跳过
	if (window == nullptr)
		GTEST_SKIP() << "SDL 视频子系统不可用";

	EXPECT_TRUE(window->valid());
	EXPECT_NE(window->native_window(), nullptr);

	//尺寸查询应为正
	uint32_t width = 0;
	uint32_t height = 0;
	window->window_size_get(width, height);
	EXPECT_GT(width, 0u);
	EXPECT_GT(height, 0u);

	//帧输入推进后可读取快照
	window->input_frame_advance(0.016);
	const Input_Frame& frame = window->input_frame_get();
	EXPECT_EQ(frame.key_pressed.size(), std::size_t{0});

	//归还窗口
	platform_context().window_destroy(window);
}

//两窗口独立：原生句柄不同，销毁其一不影响另一
TEST(Platform_Window_Test, 两个窗口句柄互相独立)
{
	Platform_Window* first = platform_context().window_create(160, 120, "平台窗口一", true);
	Platform_Window* second = platform_context().window_create(160, 120, "平台窗口二", true);
	//无视频子系统时跳过并清理
	if (first == nullptr || second == nullptr)
	{
		if (first != nullptr)
			platform_context().window_destroy(first);
		if (second != nullptr)
			platform_context().window_destroy(second);
		GTEST_SKIP() << "SDL 视频子系统不可用";
	}

	//两窗口各自持有独立原生句柄
	EXPECT_NE(first->native_window(), second->native_window());

	//销毁其一后另一仍有效
	platform_context().window_destroy(first);
	EXPECT_TRUE(second->valid());
	EXPECT_NE(second->native_window(), nullptr);

	//归还第二个
	platform_context().window_destroy(second);
}

//本窗口事件状态：尺寸变化 / 最小化 / 按键 / 退出只更新本窗口
TEST(Platform_Window_Test, 事件更新本窗口状态与输入快照)
{
	Platform_Window* window = platform_context().window_create(320, 180, "平台窗口事件测试", true);
	if (window == nullptr)
		GTEST_SKIP() << "SDL 视频子系统不可用";

	//尺寸变化事件：消费一次后清除
	SDL_Event resized{};
	resized.type = SDL_EVENT_WINDOW_RESIZED;
	resized.window.data1 = 640;
	resized.window.data2 = 360;
	window->events_feed(&resized);
	EXPECT_TRUE(window->resized_consume());
	EXPECT_FALSE(window->resized_consume());

	//最小化与恢复
	SDL_Event minimized{};
	minimized.type = SDL_EVENT_WINDOW_MINIMIZED;
	window->events_feed(&minimized);
	EXPECT_TRUE(window->minimized());
	SDL_Event restored{};
	restored.type = SDL_EVENT_WINDOW_RESTORED;
	window->events_feed(&restored);
	EXPECT_FALSE(window->minimized());

	//按键事件：推进一帧后本窗口快照可见
	SDL_Event key{};
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.scancode = SDL_SCANCODE_SPACE;
	key.key.repeat = false;
	key.key.down = true;
	window->events_feed(&key);
	window->input_frame_advance(0.016);
	EXPECT_TRUE(input_frame_key_down(window->input_frame_get(), INPUT_KEY_SPACE));

	//退出事件：本窗口置退出标志
	SDL_Event quit{};
	quit.type = SDL_EVENT_QUIT;
	window->events_feed(&quit);
	EXPECT_TRUE(window->close_requested());

	//归还窗口
	platform_context().window_destroy(window);
}
