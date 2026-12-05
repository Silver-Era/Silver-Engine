# 白银引擎 · EngineSystem 层（系统层）

EngineSystem 是运行时系统层，位于 `EngineFoundation` 之上、`EngineRenderer` 与应用层之下，把基础层能力组织成与具体游戏无关的四类运行时能力：

- **碰撞**：碰撞体、碰撞空间、碰撞代理器与碰撞事件
- **输入**：原始输入 → 映射 → 命令 / 轴语义，以及焦点管理
- **世界数据**：纯数据 ECS、场景中立数据（关卡 / 相机 / 光照 / 雾 / 场景清单）、粒子池
- **骨骼**：骨骼资产 / 姿态 / 链接 / 求值，并可桥接碰撞

本层在真实工作区中是**独立 git 仓库**（`Engine/EngineSystem`），通过 `EngineSystem` 分支发布。

---

## 一、分支与仓库

| 项目 | 取值 |
| --- | --- |
| 仓库地址 | `https://github.com/Silver-Era/Silver-Engine.git` |
| 远端名 | `origin` |
| 本地分支 | `main` |
| 远端目标分支 | `EngineSystem` |
| 上游跟踪 | `origin/EngineSystem` |
| 推送命令 | `git push origin main:EngineSystem` |

---

## 二、依赖链位置

```text
EngineFoundation ──▶ EngineSystem ──▶ EngineRenderer ──▶ 应用层
```

| 项目 | 内容 |
| --- | --- |
| 下层依赖 | EngineFoundation（只链接已构建 `EngineFoundation.lib`） |
| 上层消费者 | EngineRenderer、游戏应用层 |
| 产物 | `out/build/<配置>/lib/EngineSystem.lib` |
| 对外面前缀 | `BYJY_ENGINE_SYSTEM_*` |

设计约束：

- **单向依赖**：本层不引用渲染层或应用层类型
- **中立数据契约**：场景、关卡、粒子数据保持 Vulkan-free / SDL-free
- **不自动销毁逻辑对象**：实体、碰撞体、输入对象由调用者显式管理，本层只提供创建 / 卸载原语

---

## 三、技术栈

| 项目 | 取值 |
| --- | --- |
| 语言 | C++20 |
| 命名空间 | `engine` |
| 第三方依赖 | `external/bullet3`（LinearMath + BulletCollision）、`external/Lua`、`external/Sol2` |
| 构建系统 | CMake ≥ 3.20（预设 ≥ 3.25）、Ninja / Visual Studio 多配置 |
| 平台 | MSVC / x64 / Windows |

> Lua / Sol2 为早期脚本化能力保留，当前 `src/` 未直接使用。

---

## 四、目录结构

```text
EngineSystem/
├── CMakeLists.txt
├── CMakePresets.json
├── CMakeSettings.json
├── 源文件列表.cmake
├── cmake/
│   ├── 对外接口.cmake
│   └── 接入下层.cmake
├── common/
│   ├── 前置头文件包含.h
│   ├── runtime/逻辑帧.h
│   └── external/Sol2/
├── external/
│   ├── bullet3/
│   ├── Lua/
│   └── Sol2/
├── src/
│   ├── collision/             # 碰撞
│   │   ├── Common/            # 几何、运动、碰撞数据、事件词汇
│   │   ├── Collider/          # 碰撞体
│   │   ├── Collision_Region/  # 碰撞空间
│   │   ├── Collision_Proxy/   # 碰撞代理器
│   │   └── 碰撞系统运行包.h
│   ├── input/                 # 输入与焦点
│   │   ├── common/            # 输入类型、输入事件
│   │   ├── mapping/           # Input_Manager / Input_Mapping / Input_Object
│   │   └── focus/Focus_Manager/
│   └── world/                 # 世界数据
│       ├── ecs/               # 纯数据 ECS（实体、实体表、组件存储、命令缓冲）
│       ├── data/              # 场景 / 关卡 / 场景清单 / 粒子
│       └── skeleton/          # 骨骼资产 / 姿态 / 链接 / 求值
└── tests/                     # 本层用例（独立测试工程，23 份源文件）
```

---

## 五、核心架构

### 5.1 碰撞

- `Collider`：形状、位姿与运动状态，后端 bullet3 适配
- `Collision_Region`：碰撞体容器、窄相位检测；空间边界采用静态三角网格
- `Collision_Proxy`：空间 / 碰撞体编排、运动通道推进、碰撞响应与事件通知
- 结果可通过公共 API 同步获取，也可通过事件发送（默认同时发送简略事件）
- 只输出碰撞数据，不隐含创建 / 销毁逻辑

### 5.2 输入与焦点

```text
原始输入 → Input_Manager → Input_Mapping → Command / AxisState 事件 → 业务订阅者
焦点侧：Focus_Manager 维护焦点栈，延迟生效与模态闸门
```

- 映射对象由对象池承载，各持独立事件终端；映射表支持配置文件定义与实时重载
- 焦点转移延后到下一帧开头生效，同帧多次请求后写覆盖前写
- 焦点系统是输入链路的唯一权威
- 能力位：`focusable`、`enabled`、`text_sink`；禁用对象保留焦点但丢弃业务输入
- Enter / Escape 为特殊语义映射

### 5.3 ECS 与世界数据

- `Entity`：高 32 位代际 + 低 32 位槽位，0 无效
- `Entity_Table` 管理实体记录；`Store` 按类型保存组件存储；`Command_Buffer` 延迟执行结构变更
- 场景数据、关卡数据、关卡文本、场景清单均为纯数据
- 粒子：`Particle_Data` 为 CPU/GPU 共用布局（静态断言守住 std430），`Particle_Pool` 提供容量与 CPU 参考模拟

### 5.4 骨骼

- 四层：资产（共享）/ 姿态（每演员）/ 链接（碰撞映射）/ 求值
- 帧序固定：骨架姿态求值 → 按骨骼映射提交部件运动 → 碰撞步进
- 通过 `Skeleton_Link` 桥接碰撞：每帧发布 `Collision/ColliderMotion`（根部 + 部件），运动量按碰撞侧语义（平移取原点差、旋转取旋转差）
- 提供 `Skeleton/*` 事件命令（AssetLoad、Attach、BoneLocalSet、PoseApply 等）与直接 API

---

## 六、对外接口契约

`cmake/对外接口.cmake` 先并入 Foundation 对外面，再补充本层（前缀 `ENGINE_SYSTEM`）：

| 变量 | 取值 |
| --- | --- |
| `BYJY_ENGINE_SYSTEM_OUT_LIB` | `EngineSystem` |
| `BYJY_ENGINE_SYSTEM_OUT_LIBDIR` | `Engine/EngineSystem` |
| `BYJY_ENGINE_SYSTEM_OUT_INC` | `external/Sol2/include`、`external/Lua`、`external/bullet3/src` ＋ Foundation 的 `OUT_INC` |
| `DEF` / `LINK` / `SYS` | 继承 Foundation |

---

## 七、构建

前置：先构建 EngineFoundation 对应配置。

```powershell
cd Engine/EngineSystem
cmake --preset x64-Debug
cmake --build --preset build-Debug
cmake --preset x64-Release
cmake --build --preset build-Release
```

产物：`out/build/<配置>/lib/EngineSystem.lib`；头快照：`out/build/<配置>/include/Engine/EngineSystem/...`。

版本锁与快照机制同 Foundation：编译时把 Foundation 快照根排在自己的包含目录之前，保证头库同版次；本层构建后也发布自己的版本缓存与头快照。

---

## 八、测试

`tests/` 为独立 CMake 工程，使用 googletest，链接本层与 Foundation 静态库，产物 `tests/EngineSystemTests.exe`。共 23 份用例源文件，覆盖 ECS、场景、碰撞、输入、骨骼。

---

## 九、许可

许可见工程根 `LICENSE`。