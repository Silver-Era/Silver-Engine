# EngineRender · 早期 OpenGL 渲染工程（历史快照）

> 分支：`EngineRender`　性质：历史遗留，仅作追溯参考

本分支保留早期 OpenGL 学习渲染工程「learning-draw」的完整快照。**当前活跃渲染层不在本分支**：

- 源码：https://github.com/yuxingyuzhong/SilverEra-Renderer （`main`）
- 用例：同仓与本仓的 `EngineRendererTest` 分支

---

## 一、工程结构

```text
EngineRender/
├── CMakeLists.txt
├── main.cpp                # 程序入口
├── application/            # 应用层
├── glframework/            # OpenGL 框架封装（Render 类、光照、几何）
├── wrapper/                # 封装层
├── assets/                 # 资源（模型、贴图、着色器）
└── thirdParty/             # 第三方依赖（GLM、Dear ImGui 等）
```

---

## 二、环境与依赖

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

- **场景组织**：弃用数组渲染 meshes，改为场景链表递归渲染子节点
- **光照架构**：平行光、点光源、探照灯统一实现；光源数组支持多灯
- **调试面板**：Dear ImGui 面板实时调节点光源与探照灯颜色 / 参数
- **相机**：轨迹球相机，支持滚轮缩放
- **材质与光照**：环境光、漫反射、柔和高光反射，几何体可任意贴图
- **几何类**：球体、正方体、平面等基础几何体
- **渲染封装**：`Render` 类封装渲染流程

---

## 五、更新日志（原工程）

| 日期 | 变更 |
| --- | --- |
| 2026-11-12 | 弃用数组渲染 meshes，改用场景链表递归渲染；配置 ImGui，实现点光源与探照灯颜色调试面板 |
| 2026-11-11 | 使用光源数组，可创建多个灯光 |
| 2026-11-11 | 实现点光源、探照灯；合并平行光 / 点光源 / 探照灯，优化架构 |
| 2026-11-06 | 完成 `Render` 类封装 |
| 2026-11-03 | 轨迹球相机滚轮缩放；物体漫反射；柔和高光；环境光 |
| 2026-11-02 | 完善 `Geometry` 类；球体 / 正方体 / 平面渲染；几何体可贴图 |

---

## 六、与现行渲染层的关系

现行渲染层已迁移到 Vulkan：六域子渲染器、PBR 全特性、级联阴影、≤8 级后处理链、原生 UI 控件树、动画运行时、粒子、HiZ、Cluster、GPU 驱动剔除、设备进程级共享等。本分支保留仅用于对照渲染层的早期演进，不再更新。

## 七、文档

现行渲染层架构见工作站 `Doc` 分支 `项目导航合集/main/` 下 `模块架构/Renderer/`。