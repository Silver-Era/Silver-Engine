//动画状态机与片段工具测试（2026-12-18）：状态切换 / 过渡权重 / 1D 混合 / 事件 / 根运动 / 压缩
#include <gtest/gtest.h>

#include "Engine/EngineRenderer/src/render/Animation/动画状态机.h"
#include "Engine/EngineRenderer/src/render/Animation/动画工具.h"

namespace
{
	//构造最小合法片段（单平移轨道，时长 1 秒）
	std::shared_ptr<const SilverEngine::Animation_Clip> clip_make(const std::string& name,
		bool with_event = false)
	{
		auto clip = std::make_shared<SilverEngine::Animation_Clip>();
		clip->name = name;
		clip->duration = 1.0f;
		SilverEngine::Animation_Track track;
		track.bone = "root";
		track.channel = SilverEngine::Animation_Channel::Translation;
		track.interpolation = SilverEngine::Animation_Interpolation::Linear;
		SilverEngine::Animation_Key first;
		first.time = 0.0f;
		track.keys.push_back(first);
		SilverEngine::Animation_Key last;
		last.time = 1.0f;
		last.value[0] = 1.0f;
		track.keys.push_back(last);
		clip->tracks.push_back(track);
		if (with_event)
		{
			SilverEngine::Animation_Event event;
			event.time = 0.05f;
			event.name = "footstep";
			clip->events.push_back(event);
		}
		return clip;
	}

	//构造三状态状态机（Idle / Walk（1D 混合）/ Jump）
	SilverEngine::Animation_State_Machine machine_make(void)
	{
		SilverEngine::Animation_State_Machine machine;
		SilverEngine::Animation_Parameter grounded;
		grounded.name = "grounded";
		grounded.type = SilverEngine::Animation_Parameter_Type::Bool;
		grounded.bool_value = true;
		machine.parameters.push_back(grounded);
		SilverEngine::Animation_Parameter speed;
		speed.name = "speed";
		speed.type = SilverEngine::Animation_Parameter_Type::Float;
		speed.float_value = 0.0f;
		machine.parameters.push_back(speed);
		SilverEngine::Animation_Parameter jump;
		jump.name = "jump";
		jump.type = SilverEngine::Animation_Parameter_Type::Trigger;
		machine.parameters.push_back(jump);

		SilverEngine::Animation_State idle;
		idle.name = "Idle";
		idle.clip = clip_make("idle", true);
		machine.states.push_back(idle);

		SilverEngine::Animation_State walk;
		walk.name = "Walk";
		walk.has_blend = true;
		walk.blend.parameter = "speed";
		walk.blend.clip_a = clip_make("walk_a");
		walk.blend.clip_b = clip_make("walk_b");
		walk.blend.threshold_a = 0.0f;
		walk.blend.threshold_b = 1.0f;
		machine.states.push_back(walk);

		SilverEngine::Animation_State jump_state;
		jump_state.name = "Jump";
		jump_state.clip = clip_make("jump");
		jump_state.loop = false;
		machine.states.push_back(jump_state);
		machine.default_state = 0;

		//Idle → Walk：speed > 0.1，过渡 0.5 秒
		SilverEngine::Animation_Transition to_walk;
		to_walk.from = 0;
		to_walk.to = 1;
		SilverEngine::Animation_Transition_Condition speed_high;
		speed_high.parameter = "speed";
		speed_high.mode = SilverEngine::Animation_Condition_Mode::Greater;
		speed_high.threshold = 0.1f;
		to_walk.conditions.push_back(speed_high);
		to_walk.duration = 0.5f;
		machine.transitions.push_back(to_walk);

		//Walk → Idle：speed < 0.1，过渡 0.2 秒
		SilverEngine::Animation_Transition to_idle;
		to_idle.from = 1;
		to_idle.to = 0;
		SilverEngine::Animation_Transition_Condition speed_low;
		speed_low.parameter = "speed";
		speed_low.mode = SilverEngine::Animation_Condition_Mode::Less;
		speed_low.threshold = 0.1f;
		to_idle.conditions.push_back(speed_low);
		to_idle.duration = 0.2f;
		machine.transitions.push_back(to_idle);

		//任意状态 → Jump：trigger jump，立即切换
		SilverEngine::Animation_Transition to_jump;
		to_jump.from = -1;
		to_jump.to = 2;
		SilverEngine::Animation_Transition_Condition jump_trigger;
		jump_trigger.parameter = "jump";
		jump_trigger.mode = SilverEngine::Animation_Condition_Mode::IsTrue;
		to_jump.conditions.push_back(jump_trigger);
		to_jump.duration = 0.0f;
		machine.transitions.push_back(to_jump);
		return machine;
	}
}

//状态机：启动、片段事件、过渡权重、1D 混合权重与触发器消费
TEST(Renderer_Animation_StateMachine_Test, 状态切换与混合权重)
{
	const SilverEngine::Animation_State_Machine machine = machine_make();
	ASSERT_TRUE(SilverEngine::animation_state_machine_valid(machine));
	SilverEngine::Animation_State_Machine_Runtime runtime;
	ASSERT_TRUE(SilverEngine::animation_state_machine_start(machine, runtime));
	EXPECT_TRUE(runtime.started);
	EXPECT_EQ(runtime.current_state, 0);

	//推进 0.1 秒：触发 Idle 片段事件 footstep
	SilverEngine::Animation_State_Machine_Output output;
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.1f, output));
	EXPECT_EQ(output.current_state, 0);
	EXPECT_FALSE(output.transitioning);
	EXPECT_FLOAT_EQ(output.transition_weight, 1.0f);
	EXPECT_FLOAT_EQ(output.current_time, 0.1f);
	bool found_event = false;
	for (const std::string& event : output.events)
		if (event == "footstep")
			found_event = true;
	EXPECT_TRUE(found_event);

	//速度 0.6：Idle → Walk 过渡开始（过渡 0.5 秒）
	ASSERT_TRUE(SilverEngine::animation_state_machine_parameter_set_float(machine, runtime, "speed", 0.6f));
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.05f, output));
	EXPECT_EQ(output.current_state, 1);
	EXPECT_EQ(output.previous_state, 0);
	EXPECT_TRUE(output.transitioning);
	EXPECT_FLOAT_EQ(output.transition_weight, 0.0f);
	EXPECT_FLOAT_EQ(output.blend_weight, 0.6f);
	bool exit_event = false;
	bool enter_event = false;
	for (const std::string& event : output.events)
	{
		if (event == "state_exit:Idle")
			exit_event = true;
		if (event == "state_enter:Walk")
			enter_event = true;
	}
	EXPECT_TRUE(exit_event);
	EXPECT_TRUE(enter_event);

	//过渡中段：权重 0.5
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.25f, output));
	EXPECT_TRUE(output.transitioning);
	EXPECT_FLOAT_EQ(output.transition_weight, 0.5f);
	EXPECT_FLOAT_EQ(output.blend_weight, 0.6f);

	//过渡结束
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.3f, output));
	EXPECT_FALSE(output.transitioning);
	EXPECT_FLOAT_EQ(output.transition_weight, 1.0f);
	EXPECT_EQ(output.previous_state, -1);

	//混合权重随参数变化（夹紧到 [0,1]）
	ASSERT_TRUE(SilverEngine::animation_state_machine_parameter_set_float(machine, runtime, "speed", 1.5f));
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.0f, output));
	EXPECT_FLOAT_EQ(output.blend_weight, 1.0f);
	std::shared_ptr<const SilverEngine::Animation_Clip> clip_a;
	std::shared_ptr<const SilverEngine::Animation_Clip> clip_b;
	float blend_weight = 0.0f;
	ASSERT_TRUE(SilverEngine::animation_state_machine_clips_get(machine, runtime, clip_a, clip_b, blend_weight));
	ASSERT_NE(clip_a, nullptr);
	ASSERT_NE(clip_b, nullptr);
	EXPECT_EQ(clip_a->name, "walk_a");
	EXPECT_EQ(clip_b->name, "walk_b");
	EXPECT_FLOAT_EQ(blend_weight, 1.0f);

	//触发器：进入 Jump 并消费触发器（随后参数为 false，不再重复触发）
	ASSERT_TRUE(SilverEngine::animation_state_machine_trigger_set(machine, runtime, "jump"));
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.01f, output));
	EXPECT_EQ(output.current_state, 2);
	EXPECT_FALSE(output.transitioning);
	ASSERT_TRUE(SilverEngine::animation_state_machine_update(machine, runtime, 0.01f, output));
	EXPECT_EQ(output.current_state, 2);
	//参数类型不匹配拒绝
	EXPECT_FALSE(SilverEngine::animation_state_machine_parameter_set_float(machine, runtime, "grounded", 1.0f));
	EXPECT_FALSE(SilverEngine::animation_state_machine_parameter_set_bool(machine, runtime, "speed", true));
	EXPECT_FALSE(SilverEngine::animation_state_machine_trigger_set(machine, runtime, "speed"));
}

//状态机：非法定义拒绝与未启动拒绝
TEST(Renderer_Animation_StateMachine_Test, 非法定义与参数校验)
{
	SilverEngine::Animation_State_Machine empty;
	EXPECT_FALSE(SilverEngine::animation_state_machine_valid(empty));
	SilverEngine::Animation_State_Machine_Runtime runtime;
	EXPECT_FALSE(SilverEngine::animation_state_machine_start(empty, runtime));
	EXPECT_FALSE(runtime.started);

	//过渡目标越界
	SilverEngine::Animation_State_Machine bad = machine_make();
	bad.transitions[0].to = 99;
	EXPECT_FALSE(SilverEngine::animation_state_machine_valid(bad));
	//条件引用不存在参数
	bad = machine_make();
	bad.transitions[0].conditions[0].parameter = "missing";
	EXPECT_FALSE(SilverEngine::animation_state_machine_valid(bad));
	//混合阈值相等
	bad = machine_make();
	bad.states[1].blend.threshold_b = bad.states[1].blend.threshold_a;
	EXPECT_FALSE(SilverEngine::animation_state_machine_valid(bad));
	//未启动运行时的更新 / 参数设置拒绝
	SilverEngine::Animation_State_Machine_Runtime not_started;
	SilverEngine::Animation_State_Machine_Output output;
	EXPECT_FALSE(SilverEngine::animation_state_machine_update(machine_make(), not_started, 0.1f, output));
	EXPECT_FALSE(SilverEngine::animation_state_machine_parameter_set_float(machine_make(), not_started, "speed", 1.0f));
}

//根运动提取：总位移、平均速度与累计偏航角
TEST(Renderer_Animation_Tools_Test, 根运动提取)
{
	SilverEngine::Animation_Clip clip;
	clip.name = "run";
	clip.duration = 1.0f;
	SilverEngine::Animation_Track translation;
	translation.bone = "root";
	translation.channel = SilverEngine::Animation_Channel::Translation;
	translation.interpolation = SilverEngine::Animation_Interpolation::Linear;
	SilverEngine::Animation_Key key0;
	key0.time = 0.0f;
	translation.keys.push_back(key0);
	SilverEngine::Animation_Key key1;
	key1.time = 1.0f;
	key1.value[0] = 2.0f;
	key1.value[2] = -1.0f;
	translation.keys.push_back(key1);
	clip.tracks.push_back(translation);
	SilverEngine::Animation_Track rotation;
	rotation.bone = "root";
	rotation.channel = SilverEngine::Animation_Channel::Rotation;
	rotation.interpolation = SilverEngine::Animation_Interpolation::Linear;
	SilverEngine::Animation_Key rot0;
	rot0.time = 0.0f;
	rot0.value[3] = 1.0f;
	rotation.keys.push_back(rot0);
	SilverEngine::Animation_Key rot1;
	rot1.time = 1.0f;
	//绕 Y 轴 90 度
	rot1.value[1] = 0.70710678f;
	rot1.value[3] = 0.70710678f;
	rotation.keys.push_back(rot1);
	clip.tracks.push_back(rotation);

	SilverEngine::Animation_Root_Motion motion;
	ASSERT_TRUE(SilverEngine::animation_root_motion_extract(clip, "root", motion));
	ASSERT_EQ(motion.samples.size(), 2u);
	EXPECT_FLOAT_EQ(motion.duration, 1.0f);
	EXPECT_FLOAT_EQ(motion.total_translation[0], 2.0f);
	EXPECT_FLOAT_EQ(motion.total_translation[2], -1.0f);
	EXPECT_FLOAT_EQ(motion.average_velocity[0], 2.0f);
	EXPECT_NEAR(motion.total_yaw, 1.5707963f, 1.0e-4f);
	//缺失骨骼拒绝
	EXPECT_FALSE(SilverEngine::animation_root_motion_extract(clip, "missing", motion));
	EXPECT_TRUE(motion.samples.empty());
}

//动画压缩：共线点精简、误差容差、事件与时长保留
TEST(Renderer_Animation_Tools_Test, 动画压缩)
{
	SilverEngine::Animation_Clip clip;
	clip.name = "linear";
	clip.duration = 2.0f;
	SilverEngine::Animation_Track track;
	track.bone = "root";
	track.channel = SilverEngine::Animation_Channel::Translation;
	track.interpolation = SilverEngine::Animation_Interpolation::Linear;
	//共线线性帧（0,1,2,3,4 秒处 x = t）+ 一个偏离点（2.5 秒处 x = 4.0）
	const float times[6] = { 0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 2.5f };
	const float values[6] = { 0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 4.0f };
	for (int index = 0; index < 6; ++index)
	{
		SilverEngine::Animation_Key key;
		key.time = times[index];
		key.value[0] = values[index];
		track.keys.push_back(key);
	}
	clip.duration = 2.5f;
	clip.tracks.push_back(track);
	SilverEngine::Animation_Event event;
	event.time = 1.25f;
	event.name = "mark";
	clip.events.push_back(event);

	SilverEngine::Animation_Clip compressed;
	ASSERT_TRUE(SilverEngine::animation_clip_compress(clip, 0.01f, compressed));
	EXPECT_EQ(compressed.name, "linear");
	EXPECT_FLOAT_EQ(compressed.duration, 2.5f);
	ASSERT_EQ(compressed.events.size(), 1u);
	EXPECT_EQ(compressed.events[0].name, "mark");
	ASSERT_EQ(compressed.tracks.size(), 1u);
	//共线中间帧被精简：仅保留 0 / 1.5 / 2.0? / 2.5 等误差超限或端点（关键点是 1.5 与 2.5 附近；检查点数显著减少）
	EXPECT_LT(compressed.tracks[0].keys.size(), 6u);
	EXPECT_GE(compressed.tracks[0].keys.size(), 2u);
	//压缩前后采样误差在容差内（遍历时间点）
	for (float time = 0.0f; time <= 2.5f; time += 0.1f)
	{
		float before[4] = {};
		float after[4] = {};
		ASSERT_TRUE(SilverEngine::animation_track_sample(clip.tracks[0], time, 2.5f, false, before));
		ASSERT_TRUE(SilverEngine::animation_track_sample(compressed.tracks[0], time, 2.5f, false, after));
		for (size_t component = 0; component < 4; ++component)
			EXPECT_NEAR(after[component], before[component], 0.01f);
	}
	//非法容差拒绝
	EXPECT_FALSE(SilverEngine::animation_clip_compress(clip, -1.0f, compressed));
	EXPECT_TRUE(compressed.tracks.empty());
}
