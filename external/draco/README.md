# Draco（第三方网格压缩库）

- 来源：https://github.com/google/draco
- 版本：v1.5.7（tag `1.5.7`）
- 许可：Apache License 2.0，见同目录 `LICENSE`
- 引入日期：2026-12-17

## 文件

| 路径 | 说明 |
| --- | --- |
| `src/draco/**` | Draco 源码（编译时排除测试、工具、Maya / Unity / JavaScript 插件与 io / transcoder 目录） |
| `draco/draco_features.h` | 固定特性头（默认网格 / 点云编解码特性全开；转码器与插件关闭） |
| `LICENSE` | 原始许可文本 |

## 使用范围

- 由 `Engine/EngineFoundation/CMakeLists.txt` 将 `src/draco` 下的核心 `.cc` 直接编译进 `EngineFoundation` 静态库（不产生独立库目标，避免改变层间链接与版本缓存契约）；
- 只被 `Gltf_Loader` 内部用于解码 `KHR_draco_mesh_compression` 图元；
- Draco 头与类型不进入 Foundation 对外头快照，System / Renderer 不直接依赖 Draco。

## 升级口径

升级时整体替换 `src/`、`CMakeLists.txt`、`cmake/`、`LICENSE`，重新生成 `draco/draco_features.h`，并重跑 Foundation glTF 测试与 ultra raw.glb 验收。
