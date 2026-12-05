# 白银引擎 · EngineFoundation 层（基础层）

EngineFoundation 是分层工程中**拓扑最底层的通用基础层**：向上提供事件总线、对象与对象池、空间分区、配置 / 资产加载、日志与工具集。本层不含任何具体游戏逻辑，不感知上层存在，也不依赖窗口或图形 API。

本层在真实工作区中是**独立 git 仓库**（`Engine/EngineFoundation`），源码通过 `Silver-Engine` 仓的 `EngineFoundation` 分支发布。

---

## 一、分支与仓库

| 项目 | 取值 |
| --- | --- |
| 仓库地址 | `https://github.com/Silver-Era/Silver-Engine.git` |
| 远端名 | `origin` |
| 本地分支 | `main` |
| 远端目标分支 | `EngineFoundation` |
| 上游跟踪 | `origin/EngineFoundation` |
| 推送命令 | `git push origin main:EngineFoundation` |

---

## 二、依赖链位置

```text
EngineFoundation ──▶ EngineSystem ──▶ EngineRenderer ──▶ 应用层
   Foundation.lib        System.lib        Renderer.lib
```

| 项目 | 内容 |
| --- | --- |
| 依赖链位置 | 最底层，无下层依赖 |
| 产物 | `out/build/<配置>/lib/EngineFoundation.lib` |
| 对外面前缀 | `BYJY_ENGINE_FOUNDATION_*` |
| 可执行文件 | 不产出；由测试工程 `tests/EngineFoundationTests.exe` 承载 |

职责边界：

- 不含实体、属性、效应、场景、粒子等世界语义（属 EngineSystem）
- 不含碰撞检测（已迁至 `EngineSystem/src/collision/`）
- 不含窗口、输入采集、Vulkan、SDL3（属 EngineRenderer）

---

## 三、技术栈

| 项目 | 取值 |
| --- | --- |
| 语言 | C++20（`CMAKE_CXX_STANDARD 20`，扩展关闭） |
| 命名空间 | `engine`（辅助设施 `engine::detail`） |
| 第三方依赖 | `external/Json`（nlohmann/json）、`external/tinygltf`，源码副本随本层编入 |
| 构建系统 | CMake ≥ 3.20（预设要求 ≥ 3.25）、Ninja / Visual Studio 多配置 |
| 平台 | MSVC / x64 / Windows |

---

## 四、目录结构

```text
EngineFoundation/
├── CMakeLists.txt
├── CMakePresets.json          # x64-Debug / x64-Release
├── CMakeSettings.json
├── 源文件列表.cmake
├── LICENSE.txt
├── cmake/
│   ├── 对外接口.cmake         # BYJY_ENGINE_FOUNDATION_OUT_*
│   ├── 导出头快照.cmake
│   ├── 生成版本锚点.cmake
│   ├── 发布版本缓存.cmake
│   ├── 版本工具.cmake
│   ├── 生成源文件列表.cmake
│   ├── ar_rsp_bom.ps1
│   └── link_rsp_bom.ps1
├── common/
│   └── 前置头文件包含.h       # 统一预编译头
├── external/
│   ├── Json/nlohmann/json.hpp
│   └── tinygltf/
├── src/
│   ├── detail/                # 细粒度工具（Number_Pool、Random_Generator、查找/哈希/路径/校验/format）
│   ├── event/                 # 事件、事件终端、事件中转器、协议词汇
│   ├── loader/                # 配置加载器、Mesh/MTL/glTF 加载器
│   ├── log/                   # 日志门面、流节点树、输出目标、规则、节点缓存、配置桥接
│   ├── object/                # 对象、对象池
│   ├── spatial/               # 坐标类型、四叉树、四叉树管理器
│   └── time/                  # 计时器
└── tests/                     # 本层用例（独立测试工程，26 份源文件）
```

---

## 五、核心架构

### 5.1 事件驱动

- `Event`：类别、名称与 JSON 载荷
- `Event_Terminal`：订阅登记、权限密钥与分发
- `Event_Broker`：按协议词汇完成订阅查询与定向投递
- `Common/事件协议.h`：集中定义协议字符串，避免收发两侧漂移

### 5.2 层内依赖方向

```text
detail（无依赖）
   ▲
   ├── log
   ├── event
   ├── object
   ├── loader ──▶ event
   ├── spatial
   └── time
```

所有模块只向下依赖 `detail`，不反向引用，避免包含环。

### 5.3 典型链路

1. **配置加载**：扫描可信根与路由目录，维护脏标记缓存，变更后广播 `Config/Load`
2. **对象池**：`Number_Pool` 分配 / 回收编号；运行期键投影与比较器；`Unorder` / `Sorted` 两种排列
3. **空间检索**：四叉树建树、插入、区域检索、合并；管理器负责多树组织与扩大回调
4. **资产解析**：OBJ / MTL / glTF 解析为纯 CPU 数据，不创建 GPU 资源

---

## 六、模块概览

| 模块 | 路径 | 说明 |
| --- | --- | --- |
| 数值分配器 | `src/detail/class/Number_Pool/` | 整数编号分配与回收，支持 LIFO / FIFO |
| 随机数 | `src/detail/class/Random_Generator/` | PCG32，按整数类型生成对应范围 |
| 查找 / 哈希 / 路径 / 校验 | `src/detail/methods/` | 二分查找、哈希混合、路径转换与规范化、JSON 字段校验、format 特化 |
| 事件系统 | `src/event/` | 事件、终端、中转器、协议 |
| 配置加载 | `src/loader/config/Config_Loader/` | 可信根扫描、脏标记缓存、Config/Load 事件 |
| 网格加载 | `src/loader/assets/Mesh_Loader/` | 引擎唯一 `Mesh_Data` 定义与 OBJ 解析（顶点步长 32 字节） |
| 材质加载 | `src/loader/assets/Mtl_Loader/` | MTL → 纯字段 |
| glTF 加载 | `src/loader/assets/Gltf_Loader/` | 静态子集（节点 / primitive / PBR 材质） |
| 日志 | `src/log/` | 门面、流节点树、输出目标、规则、节点缓存、配置桥接 |
| 对象池 | `src/object/` | 调用方定位键 + 池内写键；键投影与比较器运行期注入 |
| 空间 | `src/spatial/` | 坐标类型、四叉树、四叉树管理器 |
| 计时器 | `src/time/Timer/` | `steady_clock` 多任务命名计时 |

---

## 七、对外接口契约

`cmake/对外接口.cmake` 导出六个变量（前缀 `ENGINE_FOUNDATION`）：

| 变量 | 取值 |
| --- | --- |
| `BYJY_ENGINE_FOUNDATION_OUT_LIB` | `EngineFoundation` |
| `BYJY_ENGINE_FOUNDATION_OUT_LIBDIR` | `Engine/EngineFoundation` |
| `BYJY_ENGINE_FOUNDATION_OUT_INC` | 项目根、`external/Json` |
| `BYJY_ENGINE_FOUNDATION_OUT_DEF` | 空 |
| `BYJY_ENGINE_FOUNDATION_OUT_LINK` | 空 |
| `BYJY_ENGINE_FOUNDATION_OUT_SYS` | 空 |

上层通过 `byjy_jieru_xiaceng()` 读取对外面，按 `OUT_LIB` 定位**已构建**静态库，绝不回退编译本层源码。

---

## 八、构建

前置：CMake ≥ 3.20（预设 ≥ 3.25）、支持 C++20 的 MSVC。

```powershell
cd Engine/EngineFoundation
cmake --preset x64-Debug
cmake --build --preset build-Debug
cmake --preset x64-Release
cmake --build --preset build-Release
```

产物：`out/build/<配置>/lib/EngineFoundation.lib`；头快照：`out/build/<配置>/include/Engine/EngineFoundation/...`。

### 版本锁 / 锚点 / 头快照

- 构建成功后发布「头快照 + 静态库 + 依赖记录」到 `Engine/版本缓存/`
- 全链共享 `Engine/版本锁.cmake`：留空跟随最新构建树，填哈希锁定冻结副本
- 每个产物带版次锚点，头库错配在链接期报错
- 上层把本层头快照根排在项目根之前编译

### 环境注意

1. 配置期需 UTF-8 代码页（`chcp 65001`），且在进入 VS 开发人员环境之后
2. `TMP` / `TEMP` 必须为纯 ASCII 路径（否则 `D8050`）
3. 中文源码文件名由 `ar_rsp_bom.ps1` / `link_rsp_bom.ps1` 补 BOM

---

## 九、测试

`tests/` 为独立 CMake 工程，使用 googletest，链接本层已构建静态库，产物 `tests/EngineFoundationTests.exe`。共 26 份用例源文件，覆盖工具集、事件、对象池、配置、空间与日志。

---

## 十、许可

见本层 `LICENSE.txt`。