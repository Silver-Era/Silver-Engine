# stb_image（Foundation 层外部库）

- **来源**：`nothings/stb` 的 `stb_image.h`（公共领域 / MIT 双授权，`http://nothings.org/stb`）
- **版本**：**v2.30**（文件首行自述 `stb_image - v2.30 - public domain image loader`）
- **引入方式**：按《基础开发指南 · 外部库引入约束》拷贝入库内（与 `src/` 平级的 `external/` 下），
  不使用投影文件夹、不使用绝对路径；本副本由工作区内既有副本 `Engine/EngineRenderer/external/stb/stb_image.h`
  逐字节拷贝而来（同一工作区既存版本，避免联网取用不同版本）。
- **使用范围**：仅 Foundation 图像加载器（`src/loader/assets/Texture_Loader/core/图像加载器.cpp`）定义
  `STB_IMAGE_IMPLEMENTATION`，供系统层导入器做纹理深度校验；渲染层仍保留自己的副本与实现单元。
- **已启用的功能面**：仅解码（PNG / JPG / BMP / TGA / HDR 等 stb 支持的格式），未引入 `stb_image_write.h`，
  未启用 `STBI_NO_*` 裁剪宏。
