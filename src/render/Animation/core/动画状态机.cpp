//获取状态机声明
#include "src/render/Animation/动画状态机.h"

namespace SilverEngine
{
	namespace
	{
		//按名称查找运行时参数
		Animation_Parameter* runtime_parameter_find(Animation_State_Machine_Runtime& runtime,
			const std::string& name)
		{
			for (Animation_Parameter& parameter : runtime.parameters)
				if (parameter.name == name)
					return &parameter;
			return nullptr;
		}

		//按名称查找运行时参数（只读）
		const Animation_Parameter* runtime_parameter_find(const Animation_State_Machine_Runtime& runtime,
			const std::string& name)
		{
			for (const Animation_Parameter& parameter : runtime.parameters)
				if (parameter.name == name)
					return &parameter;
			return nullptr;
		}

		//按名称查找定义参数
		const Animation_Parameter* machine_parameter_find(const Animation_State_Machine& machine,
			const std::string& name)
		{
			for (const Animation_Parameter& parameter : machine.parameters)
				if (parameter.name == name)
					return &parameter;
			return nullptr;
		}

		//状态时长（普通状态取片段时长；混合状态取两片段时长较大者）
		float state_duration_get(const Animation_State& state)
		{
			if (state.has_blend)
			{
				const float duration_a = state.blend.clip_a ? state.blend.clip_a->duration : 0.0f;
				const float duration_b = state.blend.clip_b ? state.blend.clip_b->duration : 0.0f;
				return duration_a > duration_b ? duration_a : duration_b;
			}
			return state.clip ? state.clip->duration : 0.0f;
		}

		//状态时间推进（循环回绕 / 非循环夹紧）
		float state_time_advance(float time, float advance, float duration, bool loop)
		{
			if (duration <= 0.0f)
				return 0.0f;
			float next = time + advance;
			if (loop)
			{
				next = std::fmod(next, duration);
				if (next < 0.0f)
					next += duration;
				return next;
			}
			if (next < 0.0f)
				return 0.0f;
			if (next > duration)
				return duration;
			return next;
		}

		//收集单个片段在区间内的事件名（复用片段事件口径）
		void clip_events_collect(const Animation_Clip& clip, float begin, float end, bool loop,
			std::vector<std::string>& events)
		{
			std::vector<const Animation_Event*> collected;
			if (!animation_events_collect(clip, begin, end, loop, collected))
				return;
			for (const Animation_Event* event : collected)
				if (event != nullptr)
					events.push_back(event->name);
		}

		//状态活动片段事件收集（混合状态分别收集两片段）
		void state_events_collect(const Animation_State& state, float begin, float end,
			std::vector<std::string>& events)
		{
			if (state.has_blend)
			{
				if (state.blend.clip_a)
					clip_events_collect(*state.blend.clip_a, begin, end, state.loop, events);
				if (state.blend.clip_b)
					clip_events_collect(*state.blend.clip_b, begin, end, state.loop, events);
			}
			else if (state.clip)
				clip_events_collect(*state.clip, begin, end, state.loop, events);
		}

		//条件求值（同时输出命中的触发器参数名，供切换后消费）
		bool condition_evaluate(const Animation_Transition_Condition& condition,
			const Animation_State_Machine_Runtime& runtime, std::string* trigger_consumed)
		{
			const Animation_Parameter* parameter = runtime_parameter_find(runtime, condition.parameter);
			if (parameter == nullptr)
				return false;
			if (condition.mode == Animation_Condition_Mode::IsTrue)
			{
				if (parameter->type == Animation_Parameter_Type::Bool)
					return parameter->bool_value;
				if (parameter->type == Animation_Parameter_Type::Trigger)
				{
					if (!parameter->trigger_pending)
						return false;
					if (trigger_consumed != nullptr)
						*trigger_consumed = condition.parameter;
					return true;
				}
				return parameter->float_value != 0.0f;
			}
			if (condition.mode == Animation_Condition_Mode::IsFalse)
			{
				if (parameter->type == Animation_Parameter_Type::Bool)
					return !parameter->bool_value;
				if (parameter->type == Animation_Parameter_Type::Trigger)
					return !parameter->trigger_pending;
				return parameter->float_value == 0.0f;
			}
			//数值比较（Bool 按 0 / 1；Trigger 按待消费 0 / 1）
			float value = parameter->float_value;
			if (parameter->type == Animation_Parameter_Type::Bool)
				value = parameter->bool_value ? 1.0f : 0.0f;
			else if (parameter->type == Animation_Parameter_Type::Trigger)
				value = parameter->trigger_pending ? 1.0f : 0.0f;
			if (condition.mode == Animation_Condition_Mode::Greater)
				return value > condition.threshold;
			return value < condition.threshold;
		}
	}

	//状态机定义合法性校验
	bool animation_state_machine_valid(const Animation_State_Machine& machine)
	{
		if (machine.states.empty())
			return false;
		if (machine.default_state < 0 || static_cast<size_t>(machine.default_state) >= machine.states.size())
			return false;
		//参数：名称非空唯一、数值有限
		for (size_t index = 0; index < machine.parameters.size(); ++index)
		{
			const Animation_Parameter& parameter = machine.parameters[index];
			if (parameter.name.empty() || !std::isfinite(parameter.float_value))
				return false;
			for (size_t other = 0; other < index; ++other)
				if (machine.parameters[other].name == parameter.name)
					return false;
		}
		//状态：名称非空唯一、片段合法、速度合法
		for (size_t index = 0; index < machine.states.size(); ++index)
		{
			const Animation_State& state = machine.states[index];
			if (state.name.empty() || !std::isfinite(state.speed) || state.speed <= 0.0f)
				return false;
			for (size_t other = 0; other < index; ++other)
				if (machine.states[other].name == state.name)
					return false;
			if (state.has_blend)
			{
				const Animation_Blend_1D& blend = state.blend;
				if (blend.parameter.empty() || machine_parameter_find(machine, blend.parameter) == nullptr)
					return false;
				if (!blend.clip_a || !blend.clip_b || !animation_clip_valid(*blend.clip_a)
					|| !animation_clip_valid(*blend.clip_b))
					return false;
				if (!std::isfinite(blend.threshold_a) || !std::isfinite(blend.threshold_b)
					|| blend.threshold_b == blend.threshold_a)
					return false;
			}
			else
			{
				if (!state.clip || !animation_clip_valid(*state.clip))
					return false;
			}
		}
		//过渡：下标范围、时长与条件
		for (const Animation_Transition& transition : machine.transitions)
		{
			if (transition.to < 0 || static_cast<size_t>(transition.to) >= machine.states.size())
				return false;
			if (transition.from != -1 && (transition.from < 0
				|| static_cast<size_t>(transition.from) >= machine.states.size()))
				return false;
			if (!std::isfinite(transition.duration) || transition.duration < 0.0f)
				return false;
			if (!std::isfinite(transition.exit_time) || transition.exit_time < 0.0f)
				return false;
			for (const Animation_Transition_Condition& condition : transition.conditions)
			{
				if (condition.parameter.empty() || machine_parameter_find(machine, condition.parameter) == nullptr)
					return false;
				if (!std::isfinite(condition.threshold))
					return false;
			}
		}
		return true;
	}

	//启动状态机运行时
	bool animation_state_machine_start(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime)
	{
		runtime = Animation_State_Machine_Runtime{};
		if (!animation_state_machine_valid(machine))
			return false;
		runtime.parameters = machine.parameters;
		runtime.current_state = machine.default_state;
		runtime.current_time = 0.0f;
		runtime.previous_state = -1;
		runtime.previous_time = 0.0f;
		runtime.transitioning = false;
		runtime.transition_elapsed = 0.0f;
		runtime.transition_duration = 0.0f;
		runtime.started = true;
		return true;
	}

	//参数设置：布尔
	bool animation_state_machine_parameter_set_bool(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name, bool value)
	{
		(void)machine;
		if (!runtime.started)
			return false;
		Animation_Parameter* parameter = runtime_parameter_find(runtime, name);
		if (parameter == nullptr || parameter->type != Animation_Parameter_Type::Bool)
			return false;
		parameter->bool_value = value;
		return true;
	}

	//参数设置：浮点
	bool animation_state_machine_parameter_set_float(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name, float value)
	{
		(void)machine;
		if (!runtime.started || !std::isfinite(value))
			return false;
		Animation_Parameter* parameter = runtime_parameter_find(runtime, name);
		if (parameter == nullptr || parameter->type != Animation_Parameter_Type::Float)
			return false;
		parameter->float_value = value;
		return true;
	}

	//触发触发器
	bool animation_state_machine_trigger_set(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, const std::string& name)
	{
		(void)machine;
		if (!runtime.started)
			return false;
		Animation_Parameter* parameter = runtime_parameter_find(runtime, name);
		if (parameter == nullptr || parameter->type != Animation_Parameter_Type::Trigger)
			return false;
		parameter->trigger_pending = true;
		return true;
	}

	//读取参数：布尔
	bool animation_state_machine_parameter_get_bool(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime, const std::string& name, bool& value_out)
	{
		(void)machine;
		if (!runtime.started)
			return false;
		const Animation_Parameter* parameter = runtime_parameter_find(runtime, name);
		if (parameter == nullptr || parameter->type != Animation_Parameter_Type::Bool)
			return false;
		value_out = parameter->bool_value;
		return true;
	}

	//读取参数：浮点
	bool animation_state_machine_parameter_get_float(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime, const std::string& name, float& value_out)
	{
		(void)machine;
		if (!runtime.started)
			return false;
		const Animation_Parameter* parameter = runtime_parameter_find(runtime, name);
		if (parameter == nullptr || parameter->type != Animation_Parameter_Type::Float)
			return false;
		value_out = parameter->float_value;
		return true;
	}

	//推进状态机
	bool animation_state_machine_update(const Animation_State_Machine& machine,
		Animation_State_Machine_Runtime& runtime, float delta_seconds,
		Animation_State_Machine_Output& output)
	{
		output = Animation_State_Machine_Output{};
		if (!runtime.started || !std::isfinite(delta_seconds) || delta_seconds < 0.0f)
			return false;
		if (runtime.current_state < 0 || static_cast<size_t>(runtime.current_state) >= machine.states.size())
			return false;
		if (runtime.parameters.size() != machine.parameters.size())
			return false;

		//收集片段事件（推进前按旧时间区间）
		const Animation_State& current_state = machine.states[static_cast<size_t>(runtime.current_state)];
		const float current_advance = delta_seconds * current_state.speed;
		if (current_advance > 0.0f)
			state_events_collect(current_state, runtime.current_time,
				runtime.current_time + current_advance, output.events);
		//推进当前状态时间
		const float current_duration = state_duration_get(current_state);
		runtime.current_time = state_time_advance(runtime.current_time, current_advance,
			current_duration, current_state.loop);

		//过渡推进（上一状态时间同步推进）
		if (runtime.transitioning)
		{
			if (runtime.previous_state >= 0
				&& static_cast<size_t>(runtime.previous_state) < machine.states.size())
			{
				const Animation_State& previous_state = machine.states[static_cast<size_t>(runtime.previous_state)];
				const float previous_advance = delta_seconds * previous_state.speed;
				if (previous_advance > 0.0f)
					state_events_collect(previous_state, runtime.previous_time,
						runtime.previous_time + previous_advance, output.events);
				runtime.previous_time = state_time_advance(runtime.previous_time, previous_advance,
					state_duration_get(previous_state), previous_state.loop);
			}
			runtime.transition_elapsed += delta_seconds;
			if (runtime.transition_elapsed >= runtime.transition_duration)
			{
				runtime.transitioning = false;
				runtime.previous_state = -1;
				runtime.transition_elapsed = 0.0f;
				runtime.transition_duration = 0.0f;
			}
		}

		//非过渡状态下匹配过渡（按定义顺序取首个满足者）
		if (!runtime.transitioning)
		{
			for (const Animation_Transition& transition : machine.transitions)
			{
				if (transition.from != -1 && transition.from != runtime.current_state)
					continue;
				if (transition.has_exit_time && runtime.current_time < transition.exit_time)
					continue;
				bool satisfied = true;
				std::string consumed_trigger;
				for (const Animation_Transition_Condition& condition : transition.conditions)
				{
					if (!condition_evaluate(condition, runtime, &consumed_trigger))
					{
						satisfied = false;
						break;
					}
				}
				if (!satisfied)
					continue;
				//消费触发器
				if (!consumed_trigger.empty())
				{
					Animation_Parameter* parameter = runtime_parameter_find(runtime, consumed_trigger);
					if (parameter != nullptr)
						parameter->trigger_pending = false;
				}
				//状态切换事件
				output.events.push_back("state_exit:" + current_state.name);
				const Animation_State& target = machine.states[static_cast<size_t>(transition.to)];
				output.events.push_back("state_enter:" + target.name);
				//进入过渡
				runtime.previous_state = runtime.current_state;
				runtime.previous_time = runtime.current_time;
				runtime.current_state = transition.to;
				if (target.reset_on_enter)
					runtime.current_time = 0.0f;
				else
					runtime.current_time = state_time_advance(runtime.current_time, 0.0f,
						state_duration_get(target), target.loop);
				runtime.transitioning = transition.duration > 0.0f;
				runtime.transition_elapsed = 0.0f;
				runtime.transition_duration = transition.duration;
				break;
			}
		}

		//输出快照
		output.current_state = runtime.current_state;
		output.previous_state = runtime.previous_state;
		output.transitioning = runtime.transitioning;
		if (runtime.transitioning && runtime.transition_duration > 0.0f)
		{
			float weight = runtime.transition_elapsed / runtime.transition_duration;
			if (weight < 0.0f)
				weight = 0.0f;
			if (weight > 1.0f)
				weight = 1.0f;
			output.transition_weight = weight;
		}
		else
			output.transition_weight = 1.0f;
		output.current_time = runtime.current_time;
		output.previous_time = runtime.previous_time;

		//1D 混合权重
		const Animation_State& output_state = machine.states[static_cast<size_t>(runtime.current_state)];
		if (output_state.has_blend)
		{
			const Animation_Parameter* parameter = runtime_parameter_find(runtime, output_state.blend.parameter);
			float value = 0.0f;
			if (parameter != nullptr)
			{
				if (parameter->type == Animation_Parameter_Type::Bool)
					value = parameter->bool_value ? 1.0f : 0.0f;
				else if (parameter->type == Animation_Parameter_Type::Trigger)
					value = parameter->trigger_pending ? 1.0f : 0.0f;
				else
					value = parameter->float_value;
			}
			const float span = output_state.blend.threshold_b - output_state.blend.threshold_a;
			float weight = (value - output_state.blend.threshold_a) / span;
			if (weight < 0.0f)
				weight = 0.0f;
			if (weight > 1.0f)
				weight = 1.0f;
			output.blend_weight = weight;
		}
		return true;
	}

	//取当前状态活动片段与混合权重
	bool animation_state_machine_clips_get(const Animation_State_Machine& machine,
		const Animation_State_Machine_Runtime& runtime,
		std::shared_ptr<const Animation_Clip>& clip_a_out,
		std::shared_ptr<const Animation_Clip>& clip_b_out, float& blend_weight_out)
	{
		clip_a_out.reset();
		clip_b_out.reset();
		blend_weight_out = 0.0f;
		if (!runtime.started || runtime.current_state < 0
			|| static_cast<size_t>(runtime.current_state) >= machine.states.size())
			return false;
		const Animation_State& state = machine.states[static_cast<size_t>(runtime.current_state)];
		if (!state.has_blend)
		{
			clip_a_out = state.clip;
			return clip_a_out != nullptr;
		}
		clip_a_out = state.blend.clip_a;
		clip_b_out = state.blend.clip_b;
		const Animation_Parameter* parameter = runtime_parameter_find(runtime, state.blend.parameter);
		float value = 0.0f;
		if (parameter != nullptr)
		{
			if (parameter->type == Animation_Parameter_Type::Bool)
				value = parameter->bool_value ? 1.0f : 0.0f;
			else if (parameter->type == Animation_Parameter_Type::Trigger)
				value = parameter->trigger_pending ? 1.0f : 0.0f;
			else
				value = parameter->float_value;
		}
		const float span = state.blend.threshold_b - state.blend.threshold_a;
		float weight = (value - state.blend.threshold_a) / span;
		if (weight < 0.0f)
			weight = 0.0f;
		if (weight > 1.0f)
			weight = 1.0f;
		blend_weight_out = weight;
		return clip_a_out != nullptr && clip_b_out != nullptr;
	}
}
