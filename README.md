# EngineFoundationTest · 基础层用例工程

> 仓：`Silver-Era/Silver-Engine`　分支：`EngineFoundationTest`

`EngineFoundation`（基础层）的单元测试工程。基于 **googletest**，直接链接已构建的本层静态库，覆盖工具集、事件、对象池、配置、空间、日志等基础能力，不引入渲染 / 平台依赖。

---

## 一、工程结构

```text
tests/
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore              # 排除 out/、*.exe、*.pdb、*.ilk、*.obj、*.lib、*.exp
├── entry/
│   └── 薄入口.cpp          # gtest 主入口
├── src/
│   ├── 主调/
│   │   └── 引擎日志屏蔽.cpp      # 屏蔽引擎日志噪声
│   ├── 工具/
│   │   ├── 二分查找测试.cpp
│   │   ├── 哈希混合测试.cpp
│   │   ├── 引擎环境测试.cpp
│   │   ├── 数值分配器测试.cpp
│   │   ├── 数据校验器测试.cpp
│   │   ├── 日志系统测试.cpp
│   │   ├── 计时器测试.cpp
│   │   ├── 路径字符串转换测试.cpp
│   │   └── 随机数生成器测试.cpp
│   └── 核心/
│       ├── 事件中转器测试.cpp
│       ├── 事件终端测试.cpp
│       ├── 对象池测试.cpp
│       ├── 配置加载器测试.cpp
│       └── ...
└── third_party/googletest/
```

---

## 二、覆盖范围

| 模块 | 重点 |
| --- | --- |
| detail / Number_Pool | 编号分配、回收、回绕、禁用值跳过 |
| detail / Random_Generator | PCG32 区间与分布 |
| detail / 查找与哈希 | 二分查找边界、哈希混合 |
| detail / 路径工具 | 中文路径与 UTF-8 互转、规范化、可用性校验 |
| detail / 校验 | JSON 字段校验、数值校验 |
| event | 事件终端订阅 / 权限 / 分发、事件中转器定向投递 |
| object | 对象池定位键、键投影与比较器、Unorder / Sorted |
| loader | 配置加载、脏标记缓存、Config/Load 事件 |
| spatial | 坐标类型、四叉树插入 / 检索 / 合并、多树管理 |
| log | 流节点树、规则作用域、输出目标 |
| time | 计时器命名与精度 |

---

## 三、构建

前置：本层静态库已构建（`out/build/x64-<配置>/lib/EngineFoundation.lib`）。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineFoundationTests.exe` 落在本工程根。
- 配置期按构建类型选 Debug / Release 静态库；缺失即配置期硬失败。
- 中文对象名链接由本层 `cmake/link_rsp_bom.ps1` 补 UTF-8 BOM。
- MSVC 编译选项 `/WX- /utf-8 /MP`。

---

## 四、运行

```powershell
.\EngineFoundationTests.exe
.\EngineFoundationTests.exe --gtest_filter=*Object_Pool*
.\EngineFoundationTests.exe --gtest_filter=*Number_Pool*
```

测试临时文件使用 exe 目录的绝对路径读写，避免 CWD 与 exe 目录不一致导致找不到文件。

---

## 五、用例约束

- 命名表达「被测对象 + 场景 + 预期」。
- 算法类聚焦边界正确性（空容器、单元素、回绕、非法值）；API 类聚焦对外行为。
- 用例之间提取可复用公共代码，作为独立函数公用。
- 只链接本层静态库与 gtest，不引入渲染 / 平台依赖。
- 不断言内部布局；容量与计数通过公开查询接口获取。

---

## 六、相关仓库

- 被测层：`Silver-Engine` 的 `EngineFoundation` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester

---

## 七、2026-12 变更

- **命名空间**：`engine` → `SilverEngine`。
- **用例规模**：由 527 精简为 **473 例**（清理冗余用例）。
- **新增覆盖**：`Event_Identity` 构造与字段访问用例；事件中转器管理协议用例与异常路径用例。
- **仓库卫生**：忽略 Visual Studio `.vs` 临时目录并取消其跟踪。