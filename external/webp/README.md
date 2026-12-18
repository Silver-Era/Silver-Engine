# libwebp（解码子集）

- 来源：https://github.com/webmproject/libwebp
- 版本：v1.5.0（仅拷贝解码所需源文件：`src/dec`、`src/dsp` 公共源、`src/utils` 公共源与 `src/webp` 公共头）
- 许可：BSD-3-Clause（见 `COPYING`）
- 使用范围：仅 `EngineFoundation` 的 `Texture_Loader` 用于 WebP 探测与解码为 RGBA8；不对外暴露任何第三方类型。
- 编译方式：源文件直接编入 `EngineFoundation` 静态库，不生成独立库目标；未启用 SIMD 汇编优化路径。
