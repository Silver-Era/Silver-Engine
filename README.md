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
│   └── 薄入口.cpp       # gtest 主入口
├── src/
│   ├── ECS/             # 实体、实体表、组件存储、命令缓冲
│   ├── 场景/            # 场景 / 关卡 / 场景清单
│   ├── 碰撞/            # 碰撞体、碰撞空间、碰撞代理
│   ├── 输入/            # 输入映射、焦点
│   └── 骨骼/            # 骨骼资产、姿态、链接、求值、碰撞桥接
└── third_party/
    └── googletest/
```

---

## 二、构建

前置：按 Foundation → System 顺序构建对应配置静态库。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineSystemTests.exe` 落在本工程根。
- 缺失下层静态库时配置期硬失败。
- 中文对象名链接由 `link_rsp_bom.ps1` 补 BOM。

---

## 三、运行

```powershell
.\EngineSystemTests.exe
.\EngineSystemTests.exe --gtest_filter=骨骼*
```

测试临时文件使用 exe 目录的绝对路径读写。

---

## 四、用例约束

- 算法类（如碰撞窄相位、骨骼求值）聚焦边界正确性
- API 类聚焦对外行为，不断言内部布局
- 用例公共夹具提取为独立辅助函数
- 不引入渲染层依赖

---

## 五、相关仓库

- 被测层：`Silver-Engine` 的 `EngineSystem` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester