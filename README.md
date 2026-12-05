# 白银引擎（Silver Engine）

> 组织：`Silver-Era`　仓库：`Silver-Engine`　默认分支：`main`

白银引擎是「白银纪元」项目的引擎侧总仓。引擎按**四层 + 测试**拆分，每层独立成 git 分支（部分层同时是独立子仓库），层间通过「静态库 + 头快照 + 版本锁」连接，不通过 `add_subdirectory` 耦合源码。

---

## 一、分支布局

| 分支 | 内容 | 说明 |
| --- | --- | --- |
| `main` | 本文件 + `Engine/` 聚合目录 | 总览入口 |
| `EngineFoundation` | 基础层源码 | 纯头/工具/事件/对象池/空间/配置/日志/加载 |
| `EngineSystem` | 系统层源码 | ECS、世界数据、输入、碰撞、骨骼 |
| `EngineRender` | 早期 OpenGL 渲染工程快照 | 历史遗留，活跃渲染层在 `SilverEra-Renderer` |
| `EngineRendererTest` | 渲染层单元测试工程 | gtest，204 份用例源文件 |
| `EngineFoundationTest` | 基础层单元测试工程 | gtest |
| `EngineSystemTest` | 系统层单元测试工程 | gtest |
| `Doc` | 工作站文档 | 项目导航、任务报告、自主迭代记录 |

> 渲染层活跃仓库：`https://github.com/yuxingyuzhong/SilverEra-Renderer`（`main` 为源码、`EngineRendererTest` 为用例）。

---

## 二、目录结构（main）

```text
Silver-Engine/
├── README.md
└── Engine/            # 四层聚合目录（各层在真实工作区中为独立子仓库）
    ├── EngineFoundation/
    ├── EngineSystem/
    └── EngineRenderer/
```

---

## 三、分层与依赖

```text
EngineFoundation ──▶ EngineSystem ──▶ EngineRenderer ──▶ 应用层（Silver-Era / Stardust-Danmaku）
   Foundation.lib        System.lib        Renderer.lib
```

- 依赖方向单向，禁止反向引用。
- 上层只链接**已构建**的下层静态库，不编译下层源码。
- 层间数据契约使用中立类型（Vulkan-free / SDL-free），渲染层消费中立数据。

---

## 四、构建

### 4.1 顺序

必须按 Foundation → System → Renderer 顺序构建，每层先构建静态库再构建其测试工程。

```powershell
cd Engine/EngineFoundation
cmake --preset x64-Debug
cmake --build --preset build-Debug

cd ../EngineSystem
cmake --preset x64-Debug
cmake --build --preset build-Debug

cd ../EngineRenderer
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

Release 换成 `x64-Release` / `build-Release`。

### 4.2 版本锁与头快照

- 全链共享 `Engine/版本锁.cmake`：三层 × Debug/Release 共六条锁。
- 留空 = 跟随下层最新构建树；填哈希 = 锁定到 `Engine/版本缓存/` 中的冻结副本。
- 每层构建后发布「头快照 + 静态库 + 依赖记录」，上层把下层头快照根排在项目根之前编译。
- 每个构建产物带**版次锚点**，头与库不同版次时链接期直接报错。
- 错配检测：上层引用的下层头必须存在于对应版本头快照，缺失在配置期报错。

### 4.3 环境注意

1. 配置期需 UTF-8 代码页（`chcp 65001`），且在进入 VS 开发人员环境之后执行。
2. `TMP` / `TEMP` 必须为纯 ASCII 路径，否则 MSVC 报 `D8050`。
3. 中文源码文件名由 `link_rsp_bom.ps1` 为链接响应文件补 UTF-8 BOM。
4. Debug / Release 主工程输出同名，测完 Release 需删除 exe 再链接 Debug。

---

## 五、测试

- 用例已下放各层：`Engine/EngineFoundation/tests`、`Engine/EngineSystem/tests`、`Engine/EngineRenderer/tests`。
- 测试工程使用 googletest，链接本层已构建静态库，产物落在各层 `tests/` 根。
- 渲染测试需本层着色器同版次拷贝，且用例数最多（约 1220 例）。

---

## 六、文档

完整架构、模块职责与运行链路见 `Doc` 分支的工作站文档：

- `项目导航合集/main/`：逐版次项目架构与模块架构
- `自主迭代合集/渲染核心/`：渲染核心逐轮迭代记录与能力汇总
- `任务报告合集/`：任务执行计划与报告

---

## 七、许可

见各层 `LICENSE` / `LICENSE.txt`。