# 白银纪元 · Engine 聚合层

本分支（远端 `Engine`）是「白银纪元」引擎侧的**聚合快照**，创建于 2026-11-15：把 `EngineFoundation` 与 `EngineSystem` 两个子层合入 `Engine/` 目录，并提供聚合层构建脚本，便于在一个分支内查看完整的引擎侧源码。

> 本分支为聚合视图；各层在独立分支维护：`EngineFoundation`、`EngineSystem`、`EngineRender`（OpenGL 渲染工程）。个人仓库 `SilverEra-Renderer` 另有一套 Vulkan 渲染实现。

---

## 目录内容

```text
Engine/
├── CMakeLists.txt        # 聚合层入口：自检两个子层静态库齐备
├── CMakePresets.json     # x64-Debug / x64-Release
├── 版本锁.cmake          # 全链版本锁
├── cmake/
│   ├── 接入下层.cmake
│   └── 对外接口.cmake    # 聚合面：BYJY_ENGINE_*，转发 EngineSystem + EngineFoundation
├── EngineFoundation/     # 引擎核心层源码快照
└── EngineSystem/         # 引擎系统层源码快照
```

聚合层不编源码、不产出静态库：`BYJY_ENGINE_OUT_LIB` 转发 `EngineSystem;EngineFoundation`，让应用层只接一次。

---

## 依赖方向

```text
EngineFoundation ──▶ EngineSystem ──▶ Engine（聚合，无产物） ──▶ Application/{Test, Game}
```

渲染层（EngineRenderer）不并入聚合面：它依赖 EngineSystem，由应用层在聚合面之外单独链接。

---

## 构建

前置条件：先按顺序构建 `Engine/EngineFoundation` 与 `Engine/EngineSystem` 的对应配置（版本锁留空时跟随最新构建树）。

```powershell
cd Engine
cmake --preset x64-Debug
cmake --build --preset build-Debug

cmake --preset x64-Release
cmake --build --preset build-Release
```

聚合层构建只做自检：任一子层静态库缺失即配置期硬失败。

---

## 与各分支的关系

| 内容 | 分支／仓库 |
| --- | --- |
| EngineFoundation | `EngineFoundation` 分支（`Engine/EngineFoundation/` 独立仓库） |
| EngineSystem | `EngineSystem` 分支（`Engine/EngineSystem/` 独立仓库） |
| 渲染层 | 独立仓库 `SilverEra-Renderer`（`main`） |
| 测试层 | `Test` 分支 |
| 游戏层 | `Game` 分支 |
| 工作站文档 | `Doc` 分支 |

各层 README 见对应分支根目录；顶层总览见 `main` 分支的 `README.md`。


---

## 附录 A、当前分支布局（2026-12 更新）

| 分支 | 内容 | 现状 |
| --- | --- | --- |
| `main` | 本文件与 `Engine/` 聚合目录 | 总览入口 |
| `EngineFoundation` | 基础层源码 | 独立子仓库，产物 `EngineFoundation.lib` |
| `EngineSystem` | 系统层源码 | 独立子仓库，产物 `EngineSystem.lib` |
| `EngineRender` | OpenGL 渲染工程 | 独立渲染实现 |
| `EngineRendererTest` | 渲染层用例工程 | googletest，约 204 份源文件 / 1220 例 |
| `EngineFoundationTest` | 基础层用例工程 | googletest，26 份源文件 |
| `EngineSystemTest` | 系统层用例工程 | googletest，23 份源文件 |
| `Doc` | 工作站文档 | 项目导航 / 任务报告 / 自主迭代记录 |

> 渲染相关分支：本仓 `EngineRender`（OpenGL 渲染工程）与 `EngineRendererTest`（用例）；个人仓库 `SilverEra-Renderer` 提供 Vulkan 渲染实现。

## 附录 B、完整构建顺序

```powershell
# 1) 基础层
cd Engine/EngineFoundation
cmake --preset x64-Debug
cmake --build --preset build-Debug

# 2) 系统层
cd ../EngineSystem
cmake --preset x64-Debug
cmake --build --preset build-Debug

# 3) 渲染层
cd ../EngineRenderer
cmake --preset x64-Debug
cmake --build --preset build-Debug

# 4) 各层测试
cd ../EngineFoundation/tests
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

Release 将 `x64-Debug` / `build-Debug` 换成 `x64-Release` / `build-Release`。

## 附录 C、版本锁与锚点

- `Engine/版本锁.cmake` 保存三层 × Debug/Release 六条锁。
- 锁值留空：跟随该层最新构建树；填哈希：锁定 `Engine/版本缓存/` 中的冻结副本。
- 每层构建产出带版次锚点，头与库不同版次时链接期直接报错。
- 上层引用的下层头必须存在于对应版本头快照，缺失在配置期报错。
- 版本锁由工作站 `升级测试锁.ps1` 成套写入；双配置构建由 `构建双配置.ps1` 执行。

---

## 附录 D、2026-12 构建补充

- 聚合层已补包配置目标（`PKG_DEPS_CONFIG`），并同步升级 System 版本锁与多配置修正。
- 四层共享的接入 / 版本解析脚本位于 `EngineFoundation/cmake/接入下层.cmake`（全仓单一副本）。
- 命名空间已全量改为 `SilverEngine`；SDL3 与平台窗口 / 输入下沉到 EngineSystem，产出 `EngineSDL3.lib`；bullet3 独立为 `EngineBullet3.lib`。