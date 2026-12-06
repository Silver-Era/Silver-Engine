#
# =============================================================================
# Engine/EngineSystem 源文件列表（生成物，勿手改）
# -----------------------------------------------------------------------------
# 生成方式
#     由 Engine/EngineFoundation/cmake/生成源文件列表.cmake 在每轮配置时自动维护：把
#     file(GLOB_RECURSE) 的扫描结果与本文件比对（按路径集合），仅在集合有差异时
#     整体写回。
#
# 为什么要这个文件
#     CMakeLists 用 GLOB 收集源文件时，构建脚本里没有任何「具体文件名」。
#     Visual Studio 的文件视图改名 / 迁移操作，靠 File API 的 backtrace 找
#     「可改写的引用」；backtrace 只落在「把源文件直接加入 target 的那条命令」
#     上。本文件用 target_sources 直接列出文件名的字面量，于是 VS 的改写就会落到
#     本文件上；而本文件被 CMakeLists include，属配置依赖，被改写即触发重新配置。
#
# 维护
#     - 不要手工编辑。新增 / 删除 / 改名文件后，下一轮配置自动刷新。
#     - 路径一律相对本层根目录（Engine/EngineSystem），与 VS 改写后的写法一致。
#     - 这里是这些文件的「唯一」加入点：CMakeLists 的 add_library 不再传这些源文件，
#       否则 backtrace 会归到 add_library 上，VS 就又无法改写了。
# =============================================================================
#
target_sources(EngineSystem PRIVATE
    "src/collision/Collider/backend/core/几何装配.cpp"
    "src/collision/Collider/backend/core/运动推进.cpp"
    "src/collision/Collider/core/碰撞体.cpp"
    "src/collision/Collision_Proxy/backend/core/碰撞体编排.cpp"
    "src/collision/Collision_Proxy/backend/core/空间编排.cpp"
    "src/collision/Collision_Proxy/core/事件交互.cpp"
    "src/collision/Collision_Proxy/core/碰撞体管理.cpp"
    "src/collision/Collision_Proxy/core/碰撞体配置.cpp"
    "src/collision/Collision_Proxy/core/空间管理.cpp"
    "src/collision/Collision_Proxy/core/空间边界与配置.cpp"
    "src/collision/Collision_Proxy/core/运动管理.cpp"
    "src/collision/Collision_Region/backend/core/空间后端.cpp"
    "src/collision/Collision_Region/core/检测执行.cpp"
    "src/collision/Collision_Region/core/碰撞体管理.cpp"
    "src/collision/Collision_Region/core/空间与边界.cpp"
    "src/collision/Collision_Region/core/跨越通知.cpp"
    "src/input/aggregator/core/SDL事件适配.cpp"
    "src/input/aggregator/core/帧锁存.cpp"
    "src/input/aggregator/core/系统输入桥.cpp"
    "src/input/aggregator/core/输入发布.cpp"
    "src/input/aggregator/输入查询.cpp"
    "src/input/focus/Focus_Manager/core/事件处理.cpp"
    "src/input/focus/Focus_Manager/core/接入与广播.cpp"
    "src/input/focus/Focus_Manager/core/模态闸门.cpp"
    "src/input/focus/Focus_Manager/core/焦点转移.cpp"
    "src/input/mapping/Input_Manager/core/原始输入.cpp"
    "src/input/mapping/Input_Manager/core/对象生命周期.cpp"
    "src/input/mapping/Input_Manager/core/接入与分发.cpp"
    "src/input/mapping/Input_Manager/core/映射查询.cpp"
    "src/input/mapping/Input_Manager/core/配置加载.cpp"
    "src/input/mapping/Input_Mapping/core/映射解析.cpp"
    "src/input/mapping/Input_Mapping/core/轴解析.cpp"
    "src/input/mapping/Input_Mapping/core/键位解析.cpp"
    "src/platform/平台上下文.cpp"
    "src/platform/平台窗口.cpp"
    "src/world/data/particle/Particle_Data/core/粒子数据.cpp"
    "src/world/data/particle/Particle_Pool/core/粒子系统.cpp"
    "src/world/data/scene/Level/core/关卡变换.cpp"
    "src/world/data/scene/Level/core/关卡文本.cpp"
    "src/world/data/scene/Manifest/core/场景清单解析.cpp"
    "src/world/ecs/command/Command_Buffer/core/命令缓冲.cpp"
    "src/world/ecs/entity/Entity_Table/core/实体表.cpp"
    "src/world/ecs/storage/Store/core/存储.cpp"
    "src/world/skeleton/Skeleton_Asset/core/骨骼资产.cpp"
    "src/world/skeleton/Skeleton_Link/core/骨骼链接.cpp"
    "src/world/skeleton/Skeleton_Pose/core/骨骼姿态.cpp"
    "src/world/skeleton/Skeleton_System/core/事件发布.cpp"
    "src/world/skeleton/Skeleton_System/core/事件处理.cpp"
    "src/world/skeleton/Skeleton_System/core/姿态查询.cpp"
    "src/world/skeleton/Skeleton_System/core/姿态求值.cpp"
    "src/world/skeleton/Skeleton_System/core/挂载管理.cpp"
    "src/world/skeleton/Skeleton_System/core/资产登记.cpp"
    "src/world/skeleton/Skeleton_System/core/部件驱动.cpp"
)

# 头文件不参与编译，只为让 IDE 建立文件索引；同样经 target_sources 列出，
# 使头文件改名 / 迁移时 VS 也能改写引用
target_sources(EngineSystem PRIVATE
    "common/runtime/逻辑帧.h"
    "common/前置头文件包含.h"
    "src/collision/Collider/backend/碰撞体后端.h"
    "src/collision/Collider/backend/碰撞体后端_内部.h"
    "src/collision/Collider/局部命名空间使用.h"
    "src/collision/Collider/碰撞体.h"
    "src/collision/Collision_Proxy/backend/代理后端.h"
    "src/collision/Collision_Proxy/局部命名空间使用.h"
    "src/collision/Collision_Proxy/碰撞代理器.h"
    "src/collision/Collision_Region/backend/空间后端.h"
    "src/collision/Collision_Region/backend/空间后端_内部.h"
    "src/collision/Collision_Region/局部命名空间使用.h"
    "src/collision/Collision_Region/碰撞空间.h"
    "src/collision/Common/几何类型.h"
    "src/collision/Common/字段读取.h"
    "src/collision/Common/数学转换.h"
    "src/collision/Common/碰撞事件.h"
    "src/collision/Common/碰撞数据类型.h"
    "src/collision/Common/运动类型.h"
    "src/collision/碰撞系统运行包.h"
    "src/input/aggregator/局部命名空间使用.h"
    "src/input/aggregator/系统输入桥.h"
    "src/input/aggregator/输入快照.h"
    "src/input/aggregator/输入查询.h"
    "src/input/aggregator/输入聚合.h"
    "src/input/common/输入事件.h"
    "src/input/common/输入类型.h"
    "src/input/focus/Focus_Manager/局部命名空间使用.h"
    "src/input/focus/Focus_Manager/焦点系统.h"
    "src/input/focus/焦点管理系统运行包.h"
    "src/input/mapping/Input_Manager/局部命名空间使用.h"
    "src/input/mapping/Input_Manager/输入管理器.h"
    "src/input/mapping/Input_Mapping/局部命名空间使用.h"
    "src/input/mapping/Input_Mapping/输入映射.h"
    "src/input/mapping/Input_Object/映射对象.h"
    "src/input/mapping/输入映射系统运行包.h"
    "src/platform/平台上下文.h"
    "src/platform/平台窗口.h"
    "src/world/data/particle/Particle_Data/粒子数据.h"
    "src/world/data/particle/Particle_Pool/粒子系统.h"
    "src/world/data/scene/Level/关卡数据.h"
    "src/world/data/scene/Level/关卡文本.h"
    "src/world/data/scene/Level/场景数据.h"
    "src/world/data/scene/Level/局部命名空间使用.h"
    "src/world/data/scene/Manifest/场景清单.h"
    "src/world/data/scene/Manifest/局部命名空间使用.h"
    "src/world/ecs/ECS系统运行包.h"
    "src/world/ecs/command/Command_Buffer/命令缓冲.h"
    "src/world/ecs/command/Command_Buffer/局部命名空间使用.h"
    "src/world/ecs/entity/Entity/实体.h"
    "src/world/ecs/entity/Entity_Table/实体表.h"
    "src/world/ecs/entity/Entity_Table/局部命名空间使用.h"
    "src/world/ecs/storage/Component/组件存储.h"
    "src/world/ecs/storage/Store/存储.h"
    "src/world/ecs/storage/Store/局部命名空间使用.h"
    "src/world/skeleton/Common/骨骼事件.h"
    "src/world/skeleton/Common/骨骼数学.h"
    "src/world/skeleton/Skeleton_Asset/局部命名空间使用.h"
    "src/world/skeleton/Skeleton_Asset/骨骼资产.h"
    "src/world/skeleton/Skeleton_Link/局部命名空间使用.h"
    "src/world/skeleton/Skeleton_Link/骨骼链接.h"
    "src/world/skeleton/Skeleton_Pose/局部命名空间使用.h"
    "src/world/skeleton/Skeleton_Pose/骨骼姿态.h"
    "src/world/skeleton/Skeleton_System/局部命名空间使用.h"
    "src/world/skeleton/Skeleton_System/骨骼系统.h"
    "src/world/skeleton/骨骼系统运行包.h"
)
