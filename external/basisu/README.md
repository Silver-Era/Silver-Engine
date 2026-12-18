# Basis Universal（KTX2 转码器）

- 来源：https://github.com/BinomialLLC/basis_universal
- 版本：master 分支 `transcoder/` 目录（2026-12-18 抓取）
- 许可：Apache-2.0（见 `LICENSE`）
- 使用范围：仅 `EngineFoundation` 的 `Texture_Loader` 用于 KTX2 容器解析与 ETC1S / UASTC 转码为 RGBA8；
  不对外暴露任何第三方类型。
- 编译方式：`transcoder/basisu_transcoder.cpp` 直接编入 `EngineFoundation` 静态库（`/bigobj`）；
  关闭 `BASISD_SUPPORT_KTX2_ZSTD`（未引入 zstd 依赖，Zstd 超压缩的 UASTC KTX2 会被拒绝并给出原因）。
