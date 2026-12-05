# EngineRender · 早期 OpenGL 渲染工程（历史快照）

> 分支：`EngineRender`　性质：历史遗留

本分支保留的是早期 OpenGL 学习渲染工程「learning-draw」的快照，用于追溯渲染层演进。**当前活跃渲染层不在本分支**，而是独立仓库：

- 源码：https://github.com/yuxingyuzhong/SilverEra-Renderer （`main`）
- 用例：同仓 `EngineRendererTest` 分支 / 本仓 `EngineRendererTest` 分支

---

## 一、工程结构

```text
EngineRender/
├── CMakeLists.txt
├── main.cpp                # 程序入口
├── application/            # 应用层
├── glframework/            # OpenGL 框架封装
├── wrapper/                # 封装层
├── assets/                 # 资源
└── thirdParty/             # 第三方依赖
```

---

## 二、技术栈

- OpenGL
- GLM
- Dear ImGui（光照调试面板）
- CMake

---

## 三、构建

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

---

## 四、当时具备的能力

- 场景链表：弃用数组渲染 meshes，改为场景链表递归渲染
- 光照：方向光、点光源、探照灯合并与统一架构；光源数组支持多灯
- ImGui 调试面板：点光源与探照灯的颜色 / 参数调试
- 相机：轨迹球相机滚轮缩放
- 材质与光照：环境光、漫反射、柔和高光反射
- 几何体：球体、正方体、平面等基础几何，可按任意贴图
- 封装：`Render` 类封装

---

## 五、与现行渲染层的关系

现行渲染层（SilverEra Renderer）已改为 Vulkan 架构，具备 PBR、阴影级联、后处理链、原生 UI、动画、粒子、GPU 驱动剔除等能力。本分支仅作历史参考，不再更新。

## 六、文档

现行渲染层架构见工作站 `Doc` 分支 `项目导航合集/main/` 下的 `模块架构/Renderer/`。