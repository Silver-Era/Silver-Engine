# bcdec

- 来源：https://github.com/iOrange/bcdec
- 版本：v0.985（单头文件 `bcdec.h`）
- 许可：公共领域 / MIT（见 `bcdec.h` 文末 LICENSE 说明）
- 使用范围：仅 `EngineFoundation` 的 `Texture_Loader` 用于 DDS 容器内 BC1～BC5 / BC7 块解码为 RGBA8；
  不对外暴露任何第三方类型。
- 编译方式：在 `Texture_Loader/core/图像解码扩展.cpp` 内定义 `BCDEC_IMPLEMENTATION` 后包含。
