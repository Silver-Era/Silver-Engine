# EngineSystemTest · 系统层用例工程

> 仓：`Silver-Era/Silver-Engine`　分支：`EngineSystemTest`

`EngineSystem`（系统层）的单元测试工程。基于 **googletest**，链接已构建的本层与基础层静态库，覆盖 ECS、场景、碰撞、输入、骨骼。

---

## 一、工程结构

```text
tests/
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore
├── entry/
│   └── 薄入口.cpp          # gtest 主入口
├── src/
│   ├── ECS/
│   │   ├── 实体测试.cpp
│   │   ├── 实体表测试.cpp
│   │   ├── 组件存储测试.cpp
│   │   ├── 存储测试.cpp
│   │   └── 命令缓冲测试.cpp
│   ├── 场景/
│   │   └── 场景清单测试.cpp
│   ├── 碰撞/
│   │   ├── 碰撞体测试.cpp
│   │   ├── 碰撞空间测试.cpp
│   │   ├── 碰撞代理测试.cpp
│   │   ├── 运动通道测试.cpp
│   │   └── 越界通知测试.cpp
│   ├── 输入/
│   │   ├── 输入映射测试.cpp
│   │   └── 焦点测试.cpp
│   └── 骨骼/
│       ├── 骨骼资产测试.cpp
│       ├── 骨骼姿态测试.cpp
│       ├── 骨骼链接测试.cpp
│       ├── 骨骼求值测试.cpp
│       ├── 骨骼碰撞桥接测试.cpp
│       ├── 骨骼事件命令测试.cpp
│       └── 骨骼动画接入测试.cpp
└── third_party/googletest/
```

---

## 二、覆盖范围

| 域 | 重点 |
| --- | --- |
| ECS | 实体句柄代际与槽位、实体表分配、按类型组件存储、命令缓冲延迟执行 |
| 场景 | 场景清单解析、关卡文本 ↔ 关卡数据 |
| 碰撞 | 碰撞体形状 / 位姿 / 运动、空间窄相位、代理器编排、运动通道步数、九探针越界判定、事件载荷与状态查询 |
| 输入 | 键位编码、映射解析、轴值、焦点栈、延迟生效、模态闸门、能力位 |
| 骨骼 | 资产共享、每演员姿态、骨骼→碰撞映射、求值帧序、`Collision/ColliderMotion` 运动量语义、`Skeleton/*` 事件命令、动画接入 |

---

## 三、构建

前置：按 Foundation → System 顺序构建对应配置静态库。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineSystemTests.exe` 落在本工程根。
- 缺失下层静态库时配置期硬失败。
- 中文对象名链接由 `link_rsp_bom.ps1` 补 BOM。

---

## 四、运行

```powershell
.\EngineSystemTests.exe
.\EngineSystemTests.exe --gtest_filter=骨骼*
.\EngineSystemTests.exe --gtest_filter=碰撞*
```

测试临时文件使用 exe 目录的绝对路径读写。

---

## 五、用例约束

- 算法类（碰撞窄相位、骨骼求值）聚焦边界正确性。
- API 类聚焦对外行为，不断言内部布局。
- 用例公共夹具提取为独立辅助函数。
- 不引入渲染层依赖。
- 骨骼用例覆盖固定帧序：姿态求值 → 部件运动提交 → 碰撞步进。

---

## 六、相关仓库

- 被测层：`Silver-Engine` 的 `EngineSystem` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester

---

## 七、2026-12 变更

- **命名空间**：`engine` → `SilverEngine`。
- **用例规模**：**167 例**（原 168，清理关卡材质实例往返 1 例）。
- **新增覆盖**：`系统输入桥测试.cpp`（平台输入聚合与系统侧输入发布链路）；骨骼 / 碰撞用例迁移到 `Event_Identity` 字段访问。
- **仓库卫生**：忽略 `.vs` 临时目录。