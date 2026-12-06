#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//系统中立键位（Input_Key 位域编码）
#include "Engine/EngineSystem/src/input/common/输入类型.h"
//帧输入快照（SDL-free）
#include "Engine/EngineSystem/src/input/aggregator/输入快照.h"

//游戏引擎命名空间
namespace SilverEngine
{
	/*
	帧输入键位查询（系统中立键位入口）
	帧快照的键位数组按 SDL 扫描码索引；本组接口以系统中立键位为入参，
	内部经 系统输入桥 的 key_of_scancode 反查得到扫描码，保持键位映射单一真源。
	UI 等消费方因此无需包含 SDL，也不直接以 Input_Key 数值作数组下标。
	*/
	//指定中立键位是否处于按住状态
	bool input_frame_key_down(const Input_Frame& frame, Input_Key key);
	//指定中立键位在本帧是否有按下沿
	bool input_frame_key_pressed(const Input_Frame& frame, Input_Key key);
}
