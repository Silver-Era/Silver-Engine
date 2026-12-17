# ufbx（第三方 FBX 解析库）

- 来源：https://github.com/ufbx/ufbx
- 版本：v0.18.0（`UFBX_HEADER_VERSION ufbx_pack_version(0, 18, 0)`）
- 许可：公共领域（Unlicense）或 MIT，二选一；见同目录 `LICENSE`
- 引入日期：2026-12-16

## 文件

| 文件 | 说明 |
| --- | --- |
| `ufbx.h` | 公开头（仅 `EngineFoundation/src/loader/assets/Fbx_Loader` 内部包含，不进入对外头快照） |
| `ufbx.c` | 单文件实现（由 `Engine/EngineFoundation/CMakeLists.txt` 显式登记编译，C11） |
| `LICENSE` | 原始许可文本 |

## 使用范围

- 只被 Foundation 的 `Fbx_Loader`（`src/loader/assets/Fbx_Loader/core/fbx加载器.cpp`）使用；
- 输入为整文件内存（`ufbx_load_memory`），不开启外部文件自动读取（`load_external_files = false`）；
- 解析结果转换为引擎自有 `Fbx_Asset`（Vulkan-free 纯 CPU 数据），ufbx 类型不越过 Foundation 边界；
- 系统层 / 渲染层不直接依赖 ufbx。

## 升级口径

升级时整体替换 `ufbx.h` / `ufbx.c` / `LICENSE`，并更新本文件版本号；随后重跑 Foundation 的 FBX 加载器测试与真实资产验收。
