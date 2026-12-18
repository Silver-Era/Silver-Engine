#pragma once
//预编译头
#include "Engine/EngineRenderer/common/前置头文件包含.h"
//获取片段 / 事件 / 采样类型
#include "Engine/EngineRenderer/src/render/Animation/动画片段.h"
#include "Engine/EngineRenderer/src/render/Animation/动画采样.h"

/*
渲染动画 · 状态机与 1D 混合（2026-12-18 新增）
本头 Vulkan-free：纯 CPU 状态推进与权重求值，只输出目标片段 / 混合权重 / 事件名，不直接写调色板；
调用方可据输出用 `animation_clip_pose_blend` 等既有接口写入演员姿态。
一期范围：状态（单片段或 1D 混合树）、bool / float / trigger 参数、条件过渡（含过渡时长与退出时间）、
片段事件与状态切换事件输出；2D 混合树与 IK 不纳入本期。
*/
namespace SilverEngine
{
	//状态机参数类型
	enum class Animation_Parameter_Type : uint8_t
	{
		//布尔参数
		Bool = 0,
		//浮点参数
		Float = 1,
		//触发器（单次消费）
		Trigger = 2,
	};

	//状态机参数（定义与运行时共用；Trigger 以 trigger_pending 表示待消费）
	struct Animation_Parameter
	{
		//参数名
		std::string name;
		//参数类型
		Animation_Parameter_Type type = Animation_Parameter_Type::Float;
		//布尔值
		bool bool_value = false;
		//浮点值
		float float_value = 0.0f;
		//触发器待消费标记
		bool trigger_pending = false;
	};

	//过渡条件比较模式
	enum class Animation_Condition_Mode : uint8_t
	{
		//为真（Bool = true / Trigger 待消费）
		IsTrue = 0,
		//为假（Bool = false / Trigger 未待消费）
		IsFalse = 1,
		//大于阈值（Float 参数）
		Greater = 2,
		//小于阈值（Float 参数）
		Less = 3,
	};

	//过渡条件（引用参数名）
	struct Animation_Transition_Condition
	{
		//参数名
		std::string parameter;
		//比较模式
		Animation_Condition_Mode mode = Animation_Condition_Mode::IsTrue;
		//阈值（仅 Greater / Less 使用）
		float threshold = 0.0f;
	};

	//1D 混合树（按 float 参数在两片段间线性混合；权重 0 = clip_a、1 = clip_b）
	struct Animation_Blend_1D
	{
		//驱动参数名（Float；Bool 按 0 / 1 取值）
		std::string parameter;
		//低阈值片段
		std::shared_ptr<const Animation_Clip> clip_a;
		//高阈值片段
		std::shared_ptr<const Animation_Clip> clip_b;
		//低阈值
		float threshold_a = 0.0f;
		//高阈值（须大于 threshold_a）
		float threshold_b = 1.0f;
	};

	//状态
	struct Animation_State
	{
		//状态名（非空且唯一）
		std::string name;
		//主片段（has_blend 为假时必填且合法）
		std::shared_ptr<const Animation_Clip> clip;
		//是否启用 1D 混合树
		bool has_blend = false;
		//1D 混合树配置（has_blend 为真时生效）
		Animation_Blend_1D blend;
		//是否循环播放
		bool loop = true;
		//播放速度倍率（> 0 且有限）
		float speed = 1.0f;
		//进入状态时是否把时间归零
		bool reset_on_enter = true;
	};

	//过渡
	struct Animation_Transition
	{
		//源状态下标（-1 = 任意状态）
		int from = -1;
		//目标状态下标
		int to = -1;
		//条件集合（全部满足才触发；空条件表示无条件立即触发）
		std::vector<Animation_Transition_Condition> conditions;
		//过渡时长（秒；0 = 立即切换）
		float duration = 0.0f;
		//是否限制源状态退出时间
		bool has_exit_time = false;
		//源状态当前时间达到该值后才允许触发（秒）
		float exit_time = 0.0f;
	};

	//状态机定义（不可变配置）
	struct Animation_State_Machine
	{
		//状态集合（非空）
		std::vector<Animation_State> states;
		//过渡集合（按顺序匹配，首个满足者触发）
		std::vector<Animation_Transition> transitions;
		//参数定义集合（名称唯一）
		std::vector<Animation_Parameter> parameters;
		//默认状态下标
		int default_state = 0;
	};

	//状态机运行时状态
	struct Animation_State_Machine_Runtime
	{
		//当前状态下标（-1 = 未启动）
		int current_state = -1;
		//上一状态下标（-1 = 不在过渡）
		int previous_state = -1;
		//当前状态时间（秒）
		float current_time = 0.0f;
		//上一状态时间（秒）
		float previous_time = 0.0f;
		//是否处于过渡中
		bool transitioning = false;
		//过渡已进行时间（秒）
		float transition_elapsed = 0.0f;
		//当前过渡总时长（秒）
		float transition_duration = 0.0f;
		//是否已启动
		bool started = false;
		//参数运行时取值（与定义同序）
		std::vector<Animation_Parameter> parameters;
	};

	//状态机单次推进输出
	struct Animation_State_Machine_Output
	{
		//当前状态下标
		int current_state = -1;
		//上一状态下标（-1 = 无过渡）
		int previous_state = -1;
		//是否处于过渡中
		bool transitioning = false;
		//过渡进度权重（0 = 完全上一状态、1 = 完全当前状态；非过渡恒 1）
		float transition_weight = 1.0f;
		//当前状态时间（秒）
		float current_time = 0.0f;
		//上一状态时间（秒）
		float previous_time = 0.0f;
		//当前状态 1D 混合权重（0 = clip_a、1 = clip_b；非混合状态恒 0）
		float blend_weight = 0.0f;
		//本次推进触发的事件名（片段事件 ＋ 状态切换事件）
		std::vector<std::string> events;
	};

	//状态机定义合法性校验（失败不修改输出）
	bool animation_state_machine_valid(const Animation_State_Machine& machine);

	//启动状态机运行时（校验定义并进入默认状态；失败清空运行时）
	bool animation_state_machine_start(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime);

	//参数设置（参数不存在或类型不匹配返回假）
	bool animation_state_machine_parameter_set_bool(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name, bool value);
	bool animation_state_machine_parameter_set_float(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name, float value);
	//触发触发器（仅 Trigger 类型）
	bool animation_state_machine_trigger_set(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name);
	//读取参数当前值（类型须匹配；未找到返回假）
	bool animation_state_machine_parameter_get_bool(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime, const std::string& name, bool& value_out);
	bool animation_state_machine_parameter_get_float(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime, const std::string& name, float& value_out);

	/*
	推进状态机（delta_seconds 须有限且非负）
	推进时间与过渡、按顺序匹配过渡并触发状态切换、收集片段事件与状态切换事件；
	失败（未启动 / 非法入参）返回假并清空输出。
	*/
	bool animation_state_machine_update(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, float delta_seconds,
		Animation_State_Machine_Output& output);

	/*
	取当前状态活动片段与混合权重（供调用方写入调色板）
	混合状态返回 clip_a / clip_b 与 blend_weight；普通状态返回 clip / 空指针与 0；失败返回假。
	*/
	bool animation_state_machine_clips_get(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime,
		std::shared_ptr<const Animation_Clip>& clip_a_out,
		std::shared_ptr<const Animation_Clip>& clip_b_out, float& blend_weight_out);
}
