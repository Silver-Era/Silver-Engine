#include "../局部命名空间使用.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//姿态求值（复用骨骼姿态模块的中立求值）
	bool Skeleton_System::pose_evaluate(Skeleton_Pose& pose) const
	{
		return skeleton_pose_world_update(pose);
	}

	//蒙皮求值（复用骨骼姿态模块的中立求值）
	bool Skeleton_System::skin_evaluate(Skeleton_Pose& pose) const
	{
		return skeleton_pose_skin_build(pose);
	}

	//帧求值
	void Skeleton_System::frame_update(ECS_Store& store)
	{
		//先求值全部姿态与蒙皮
		store.component_each<Skeleton_Pose>([this](Entity, Skeleton_Pose& pose)
			{
				//姿态脏则重算世界矩阵
				if (pose.pose_dirty)
				{
					pose_evaluate(pose);
					pose.pose_dirty = false;
					pose.skin_dirty = true;
				}
				//蒙皮脏则重建调色板
				if (pose.skin_dirty)
				{
					skin_evaluate(pose);
					pose.skin_dirty = false;
				}
			});

		//再求值部件运动（依赖本帧世界矩阵）
		store.component_each<Skeleton_Link>([this, &store](Entity entity, Skeleton_Link& link)
			{
				//链接必须依附同实体的姿态
				const Skeleton_Pose* pose = store.component_get<Skeleton_Pose>(entity);
				//姿态缺失时清空运动量
				if (!pose)
				{
					link.motions.clear();
					return;
				}
				//求值部件运动
				link_evaluate(*pose, link);
				//发布运动事件（未接入中转站时由发送通道缺失静默失败）
				motion_publish(link);
			});
	}
}
