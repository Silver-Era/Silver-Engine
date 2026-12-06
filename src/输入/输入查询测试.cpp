/*
输入查询测试（L1 无 GPU）
覆盖：帧快照按 SDL 扫描码存储，input_frame_key_down / input_frame_key_pressed
     以系统中立键位（Input_Key）查询时经系统输入桥反查，行为与扫描码一致。
*/
#include <gtest/gtest.h>

//输入聚合器（含 SDL 事件类型）与中立键位查询
#include "Engine/EngineSystem/src/input/aggregator/输入聚合.h"
#include "Engine/EngineSystem/src/input/aggregator/输入查询.h"

//游戏引擎命名空间
using namespace SilverEngine;

namespace
{
	//构造并喂入一个键盘事件
	void feed_key(Input_Aggregator& aggregator, uint32_t type, SDL_Scancode scancode)
	{
		SDL_Event event{};
		event.type = type;
		event.key.scancode = scancode;
		event.key.repeat = false;
		event.key.down = (type == SDL_EVENT_KEY_DOWN);
		aggregator.event_feed(&event);
	}

	//推进一帧（尺寸与 DPI 固定，避免窗口事件干扰）
	void advance(Input_Aggregator& aggregator)
	{
		aggregator.frame_advance(0.016, 1280, 720, 1.0f);
	}
}

//按住与按下沿：按下帧两者皆为真，次帧仅按住为真
TEST(Input_Query_Test, 中立键位按下后按住并仅首帧有按下沿)
{
	Input_Aggregator aggregator;

	//按下回车并推进一帧
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_RETURN);
	advance(aggregator);
	const Input_Frame& pressed_frame = aggregator.frame_get();
	EXPECT_TRUE(input_frame_key_down(pressed_frame, INPUT_KEY_ENTER));
	EXPECT_TRUE(input_frame_key_pressed(pressed_frame, INPUT_KEY_ENTER));
	//未按下的空格不应有边沿
	EXPECT_FALSE(input_frame_key_pressed(pressed_frame, INPUT_KEY_SPACE));

	//无新事件再推进一帧：按住保持，按下沿清除
	advance(aggregator);
	const Input_Frame& held_frame = aggregator.frame_get();
	EXPECT_TRUE(input_frame_key_down(held_frame, INPUT_KEY_ENTER));
	EXPECT_FALSE(input_frame_key_pressed(held_frame, INPUT_KEY_ENTER));
}

//抬起：按键状态与按住查询同步清除
TEST(Input_Query_Test, 中立键位抬起后按住状态清除)
{
	Input_Aggregator aggregator;

	//按下并推进
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_RETURN);
	advance(aggregator);
	ASSERT_TRUE(input_frame_key_down(aggregator.frame_get(), INPUT_KEY_ENTER));

	//抬起并推进
	feed_key(aggregator, SDL_EVENT_KEY_UP, SDL_SCANCODE_RETURN);
	advance(aggregator);
	EXPECT_FALSE(input_frame_key_down(aggregator.frame_get(), INPUT_KEY_ENTER));
}

//小键盘与字母：不同键类均能经反查命中
TEST(Input_Query_Test, 小键盘与字母键位反查命中)
{
	Input_Aggregator aggregator;

	//小键盘回车与字母 W
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_KP_ENTER);
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W);
	advance(aggregator);
	const Input_Frame& frame = aggregator.frame_get();
	EXPECT_TRUE(input_frame_key_down(frame, INPUT_KEY_KP_ENTER));
	EXPECT_TRUE(input_frame_key_down(frame, INPUT_KEY_W));
	EXPECT_FALSE(input_frame_key_down(frame, INPUT_KEY_ENTER));
}

//非法键位：无扫描码映射时按未按住、无边沿处理
TEST(Input_Query_Test, 非法中立键位返回假)
{
	Input_Aggregator aggregator;
	advance(aggregator);
	const Input_Frame& frame = aggregator.frame_get();

	//0 不是合法键位编码
	const Input_Key invalid = static_cast<Input_Key>(0);
	EXPECT_FALSE(input_frame_key_down(frame, invalid));
	EXPECT_FALSE(input_frame_key_pressed(frame, invalid));
}
