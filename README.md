# EngineFoundationTest · 基础层用例工程

> 仓：`Silver-Era/Silver-Engine`　分支：`EngineFoundationTest`

`EngineFoundation`（基础层）的单元测试工程。基于 **googletest**，直接链接已构建的本层静态库，覆盖工具集、事件、对象池、配置、空间、日志等基础能力。

---

## 一、工程结构

```text
tests/
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore           # 排除 out/、*.exe、*.pdb、*.ilk、*.obj、*.lib、*.exp
├── entry/
│   └── 薄入口.cpp       # gtest 主入口
├── src/
│   ├── 主调/            # 引擎日志屏蔽等
│   ├── 工具/            # 二分查找、哈希混合、引擎环境、数值分配器、数据校验器、日志、计时器、路径转换、随机数
│   └── 核心/            # 事件中转器、对象池、配置加载等
└── third_party/
    └── googletest/      # 测试专用副本
```

---

## 二、构建

前置：先构建本层静态库（`out/build/x64-<配置>/lib/EngineFoundation.lib`）。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineFoundationTests.exe` 落在本工程根。
- 配置期按构建类型选择 Debug / Release 静态库；缺失即配置期硬失败。
- 中文对象名链接由本层 `cmake/link_rsp_bom.ps1` 补 UTF-8 BOM。

---

## 三、运行

```powershell
.\EngineFoundationTests.exe
.\EngineFoundationTests.exe --gtest_filter=*Object_Pool*
```

测试临时文件使用 exe 目录的绝对路径读写，避免 CWD 与 exe 目录不一致导致找不到文件。

---

## 四、用例约束

- 命名表达「被测对象 + 场景 + 预期」
- 算法类聚焦边界正确性，API 类聚焦对外行为
- 用例之间提取可复用公共代码，作为独立函数公用
- 只链接本层静态库与 gtest，不引入渲染 / 平台依赖

---

## 五、相关仓库

- 被测层：`Silver-Engine` 的 `EngineFoundation` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester