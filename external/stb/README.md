# stb_truetype（渲染层外部库）

- **来源**：`nothings/stb` 的 `stb_truetype.h`（公共领域 / MIT 双授权，`http://nothings.org/stb`）
- **使用范围**：仅渲染层字体加载（`src/render/Text/core/字体加载.cpp`，唯一定义
  `STB_TRUETYPE_IMPLEMENTATION` 的编译单元）使用，供 TTF 字形度量与位图生成。
- **图像解码已下沉**：`stb_image.h` 已迁移至 `Engine/EngineFoundation/external/stb/`，
  由 EngineFoundation 图像加载器统一承担纹理探测、解码与哈希；
  渲染层 `Texture/core/纹理解码.cpp` 改为调用 Foundation 的 `texture_image_load`，不再持有图像解码副本。
- **引入方式**：按《基础开发指南 · 外部库引入约束》拷贝入库内（与 `src/` 平级的 `external/` 下），
  不使用投影文件夹、不使用绝对路径。
