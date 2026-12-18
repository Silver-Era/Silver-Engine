#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//获取片段 / 轨道 / 采样类型
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"
#include "Engine/EngineRenderer/src/render/Animation/动画采样.h"

/*
渲染动画 · 片段工具（2026-12-18 新增）
本头 Vulkan-free：提供根运动提取与动画关键帧压缩，不修改输入片段（输出独立结果）。
  1) animation_root_motion_extract —— 从指定根骨骼的平移 / 旋转轨道提取逐关键帧位移与旋转，
     并汇总总位移、平均速度与绕 Y 轴累计偏航角；一期只提供提取，不自动从片段中剥离根位移；
  2) animation_clip_compress —— 按容差精简线性 / 阶跃轨道关键帧（保留首尾帧与片段时长、事件），
     平滑轨道保持原样；压缩前后采样值误差不超过容差。
*/
namespace SilverEngine
{
	//根运动采样点
	struct Animation_Root_Motion_Sample
	{
		//时间（秒）
		float time = 0.0f;
		//根骨骼平移
		float position[3] = { 0.0f, 0.0f, 0.0f };
		//根骨骼旋转（四元数 xyzw）
		float rotation[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	};

	//根运动提取结果
	struct Animation_Root_Motion
	{
		//逐关键帧采样点（按时间升序）
		std::vector<Animation_Root_Motion_Sample> samples;
		//总位移（末采样 − 首采样）
		float total_translation[3] = { 0.0f, 0.0f, 0.0f };
		//平均速度（总位移 / 时长；时长 ≤ 0 时为零）
		float average_velocity[3] = { 0.0f, 0.0f, 0.0f };
		//绕 Y 轴累计偏航角（弧度；相邻采样差值归一化到 (−π, π] 后累加）
		float total_yaw = 0.0f;
		//片段时长（秒）
		float duration = 0.0f;
	};

	/*
	提取根运动
	root_bone 须非空；片段须合法且至少含该骨骼的平移或旋转轨道之一；
	失败返回假并清空输出。
	*/
	bool animation_root_motion_extract(const Animation_Clip& clip, const std::string& root_bone,
		Animation_Root_Motion& receiver);

	/*
	压缩动画片段关键帧
	tolerance 为线性插值误差容差（非有限或小于 0 视为非法）；失败返回假并清空输出；
	保留片段名、时长与事件；平滑（Smooth）轨道不精简；结果仍通过片段合法性校验。
	*/
	bool animation_clip_compress(const Animation_Clip& clip, float tolerance, Animation_Clip& receiver);
}
