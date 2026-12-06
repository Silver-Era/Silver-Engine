//输入查询声明
#include "Engine/EngineSystem/src/input/aggregator/输入查询.h"
//系统输入桥（扫描码 → 中立键位的唯一映射表）
#include "Engine/EngineSystem/src/input/aggregator/系统输入桥.h"

namespace SilverEngine
{
	namespace
	{
		/*
		中立键位 → 扫描码反查
		遍历全部扫描码并复用 key_of_scancode（单一真源），返回首个命中项；
		无对应扫描码时返回 INPUT_KEY_CAPACITY（非法的越界下标）。
		*/
		uint32_t scancode_of_key(Input_Key key)
		{
			//非法键位直接视为无映射
			if (!input_key_valid(key))
				return INPUT_KEY_CAPACITY;
			for (uint32_t scancode = 0; scancode < INPUT_KEY_CAPACITY; ++scancode)
				if (input_bridge::key_of_scancode(scancode) == key)
					return scancode;
			return INPUT_KEY_CAPACITY;
		}
	}

	//指定中立键位是否处于按住状态
	bool input_frame_key_down(const Input_Frame& frame, Input_Key key)
	{
		//反查扫描码
		const uint32_t scancode = scancode_of_key(key);
		//无映射按未按住处理
		if (scancode >= INPUT_KEY_CAPACITY)
			return false;
		return frame.key_held(scancode);
	}

	//指定中立键位在本帧是否有按下沿
	bool input_frame_key_pressed(const Input_Frame& frame, Input_Key key)
	{
		//反查扫描码
		const uint32_t scancode = scancode_of_key(key);
		//无映射按无按下沿处理
		if (scancode >= INPUT_KEY_CAPACITY)
			return false;
		return frame.key_pressed_check(scancode);
	}
}
