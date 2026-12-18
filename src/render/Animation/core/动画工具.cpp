//获取动画工具声明
#include "src/render/Animation/动画工具.h"

namespace SilverEngine
{
	namespace
	{
		//四元数转绕 Y 轴偏航角（弧度）
		float quat_yaw_get(const float quaternion[4])
		{
			//归一化（零长度按单位四元数）
			float x = quaternion[0];
			float y = quaternion[1];
			float z = quaternion[2];
			float w = quaternion[3];
			const float length = std::sqrt(x * x + y * y + z * z + w * w);
			if (length > 1.0e-8f)
			{
				x /= length;
				y /= length;
				z /= length;
				w /= length;
			}
			else
			{
				x = 0.0f;
				y = 0.0f;
				z = 0.0f;
				w = 1.0f;
			}
			return std::atan2(2.0f * (w * y + x * z), 1.0f - 2.0f * (y * y + x * x));
		}

		//角度差归一化到 (-π, π]
		float angle_delta_wrap(float delta)
		{
			const float pi = 3.14159265358979323846f;
			while (delta > pi)
				delta -= 2.0f * pi;
			while (delta <= -pi)
				delta += 2.0f * pi;
			return delta;
		}

		//时间表合并去重
		void times_merge_unique(std::vector<float>& times)
		{
			std::sort(times.begin(), times.end());
			times.erase(std::unique(times.begin(), times.end()), times.end());
		}

		//关键帧两点线性插值误差
		float key_interp_error(const Animation_Key& left, const Animation_Key& right,
			const Animation_Key& middle, int components)
		{
			const float span = right.time - left.time;
			if (span <= 1.0e-9f)
				return 1.0e30f;
			const float ratio = (middle.time - left.time) / span;
			float error = 0.0f;
			for (int component = 0; component < components; ++component)
			{
				const float interpolated = left.value[component]
					+ (right.value[component] - left.value[component]) * ratio;
				const float difference = std::fabs(middle.value[component] - interpolated);
				if (difference > error)
					error = difference;
			}
			return error;
		}

		//道格拉斯-普克关键帧精简（保留首尾与误差超限点）
		void keys_simplify_linear(const Animation_Track& track, float tolerance,
			std::vector<uint8_t>& keep, size_t begin, size_t end)
		{
			if (end <= begin + 1)
				return;
			const int components = track.channel == Animation_Channel::Morph ? 1 : 4;
			//寻找区间内误差最大点
			float worst_error = -1.0f;
			size_t worst_index = begin;
			for (size_t index = begin + 1; index < end; ++index)
			{
				const float error = key_interp_error(track.keys[begin], track.keys[end],
					track.keys[index], components);
				if (error > worst_error)
				{
					worst_error = error;
					worst_index = index;
				}
			}
			//最大误差在容差内：中间点全部可省略
			if (worst_error <= tolerance)
				return;
			keep[worst_index] = 1;
			keys_simplify_linear(track, tolerance, keep, begin, worst_index);
			keys_simplify_linear(track, tolerance, keep, worst_index, end);
		}

		//单轨道精简
		void track_compress(const Animation_Track& source, float tolerance, Animation_Track& target)
		{
			target = source;
			const size_t key_count = source.keys.size();
			if (key_count <= 2 || source.interpolation == Animation_Interpolation::Smooth)
				return;
			const int components = source.channel == Animation_Channel::Morph ? 1 : 4;
			if (source.interpolation == Animation_Interpolation::Step)
			{
				//阶跃：仅保留首帧与值变化超过容差的帧
				std::vector<Animation_Key> kept;
				kept.push_back(source.keys.front());
				for (size_t index = 1; index < key_count; ++index)
				{
					float difference = 0.0f;
					for (int component = 0; component < components; ++component)
					{
						const float delta = std::fabs(source.keys[index].value[component]
							- kept.back().value[component]);
						if (delta > difference)
							difference = delta;
					}
					if (difference > tolerance)
						kept.push_back(source.keys[index]);
				}
				target.keys = std::move(kept);
				return;
			}
			//线性：道格拉斯-普克
			std::vector<uint8_t> keep(key_count, 0);
			keep.front() = 1;
			keep.back() = 1;
			keys_simplify_linear(source, tolerance, keep, 0, key_count - 1);
			std::vector<Animation_Key> kept;
			kept.reserve(key_count);
			for (size_t index = 0; index < key_count; ++index)
				if (keep[index] != 0)
					kept.push_back(source.keys[index]);
			target.keys = std::move(kept);
		}
	}

	//提取根运动
	bool animation_root_motion_extract(const Animation_Clip& clip, const std::string& root_bone,
		Animation_Root_Motion& receiver)
	{
		receiver = Animation_Root_Motion{};
		//入参前置
		if (root_bone.empty() || !animation_clip_valid(clip))
			return false;
		const Animation_Track* translation = animation_track_find(clip, root_bone,
			Animation_Channel::Translation);
		const Animation_Track* rotation = animation_track_find(clip, root_bone,
			Animation_Channel::Rotation);
		//至少含一条根骨骼轨道
		if (translation == nullptr && rotation == nullptr)
			return false;
		//合并两轨道关键帧时间
		std::vector<float> times;
		if (translation != nullptr)
			for (const Animation_Key& key : translation->keys)
				times.push_back(key.time);
		if (rotation != nullptr)
			for (const Animation_Key& key : rotation->keys)
				times.push_back(key.time);
		times_merge_unique(times);
		if (times.empty())
			return false;
		//逐时间采样
		receiver.samples.reserve(times.size());
		for (float time : times)
		{
			Animation_Root_Motion_Sample sample;
			sample.time = time;
			if (translation != nullptr)
			{
				float value[4] = {};
				if (animation_track_sample(*translation, time, clip.duration, false, value))
				{
					for (size_t component = 0; component < 3; ++component)
						sample.position[component] = value[component];
				}
			}
			if (rotation != nullptr)
			{
				float value[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
				if (animation_track_sample(*rotation, time, clip.duration, false, value))
				{
					for (size_t component = 0; component < 4; ++component)
						sample.rotation[component] = value[component];
				}
			}
			receiver.samples.push_back(sample);
		}
		receiver.duration = clip.duration;
		//总位移与平均速度
		if (receiver.samples.size() >= 2)
		{
			const Animation_Root_Motion_Sample& first = receiver.samples.front();
			const Animation_Root_Motion_Sample& last = receiver.samples.back();
			for (size_t component = 0; component < 3; ++component)
				receiver.total_translation[component] = last.position[component] - first.position[component];
			if (clip.duration > 0.0f)
				for (size_t component = 0; component < 3; ++component)
					receiver.average_velocity[component] = receiver.total_translation[component] / clip.duration;
			//累计偏航角
			float previous_yaw = quat_yaw_get(first.rotation);
			for (size_t index = 1; index < receiver.samples.size(); ++index)
			{
				const float current_yaw = quat_yaw_get(receiver.samples[index].rotation);
				receiver.total_yaw += angle_delta_wrap(current_yaw - previous_yaw);
				previous_yaw = current_yaw;
			}
		}
		return true;
	}

	//压缩动画片段关键帧
	bool animation_clip_compress(const Animation_Clip& clip, float tolerance, Animation_Clip& receiver)
	{
		receiver = Animation_Clip{};
		//入参前置
		if (!animation_clip_valid(clip) || !std::isfinite(tolerance) || tolerance < 0.0f)
			return false;
		Animation_Clip compressed;
		compressed.name = clip.name;
		compressed.duration = clip.duration;
		compressed.events = clip.events;
		compressed.tracks.reserve(clip.tracks.size());
		for (const Animation_Track& track : clip.tracks)
		{
			Animation_Track result;
			track_compress(track, tolerance, result);
			compressed.tracks.push_back(std::move(result));
		}
		if (!animation_clip_valid(compressed))
			return false;
		receiver = std::move(compressed);
		return true;
	}
}
