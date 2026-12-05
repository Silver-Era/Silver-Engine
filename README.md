# SilverEra Renderer · 白银引擎渲染层

> 个人仓库：`yuxingyuzhong/SilverEra-Renderer`　默认分支：`main`
> 组织镜像：`Silver-Era/Silver-Engine` 的渲染层分支

白银引擎的渲染核心：基于 **Vulkan** 的通用 3D 渲染器，覆盖多物体写实、人物二次元与强光照表现，支持逐物体 / 逐材质风格配置，写实与二次元可在同一帧混用。公共主头不暴露 SDL3 / Vulkan / VMA，三者均为私有依赖。

---

## 一、架构总览

渲染核心以「门面 + 六域子渲染器」组织：

| 域 | 职责 |
| --- | --- |
| 设备域 | Vulkan 实例 / 物理设备 / 逻辑设备 / 调试信使 / 队列 / 设备级管线缓存 |
| 资源域 | 网格、纹理、材质、管线、渲染目标、字体 |
| 场景域 | 相机、光照、雾、场景装配、绘制项 |
| 计算域 | Compute 管线、GPU 驱动剔除 |
| 粒子域 | CPU/GPU 粒子模拟与绘制 |
| 界面域 | 原生 UI 控件树与文字 |

门面 `Renderer` 负责六域容器、生命周期转发与对外 API；每帧链路为：

```text
平台事件泵 → 帧槽录制（阴影 / 场景 pass）→ 后处理链 → 原生 UI 阶段 → 呈现
```

---

## 二、模块职责一览

| 模块 | 目录 | 一句话职责 |
| --- | --- | --- |
| 门面 | `src/render/Renderer/` | 根入口 `Renderer`，六域容器与生命周期转发 |
| 六域子渲染器 | `src/render/Renderer/core/` | 六域边界与运行链 |
| 设备 | `src/render/Device/` | Vulkan 设备与 `Device_Core` 进程级共享 |
| 平台与表面 | `src/render/Platform/` | SDL3 窗口、表面与事件泵 |
| 交换链 | `src/render/Swapchain/` | 交换链创建、重建与呈现同步 |
| 帧 | `src/render/Frame/` | 帧槽、命令录制、场景 / 后处理 / UI / 呈现链路 |
| 内存与资源 | `src/render/Memory/` | VMA 分配与资源句柄 |
| 着色器 | `src/render/Shader/` | GLSL → SPIR-V 加载与校验 |
| 管线 | `src/render/Pipeline/` | 图形管线与描述符布局 |
| 网格 | `src/render/Mesh/` | 网格数据、加载与顶点/索引缓冲 |
| 场景与相机 | `src/render/Scene/` | 相机、光照、雾与场景装配 |
| 纹理 | `src/render/Texture/` | 纹理创建、采样器与解码 |
| 渲染目标 | `src/render/RenderTarget/` | 离屏目标与格式 / 深度附件 |
| 文字 | `src/render/Text/` | TTF 图集、文字布局与几何 |
| 界面控件树 | `src/render/UI/` | 原生 `Ui_Context` 控件树与 `Ui_Renderer` |
| 粒子系统 | `src/render/Particle/` | CPU/GPU 粒子模拟与绘制 |
| 计算 | `src/render/Compute/` | Compute 管线与 GPU 驱动剔除 |
| Cluster | `src/render/Cluster/` | 光照分簇 |
| HiZ | `src/render/HiZ/` | 深度金字塔与遮挡测试 |
| GPU 驱动 | `src/render/GPU驱动/` | 实例包围体与 GPU 剔除数据 |
| 线程 | `src/render/Thread/` | 作业分派与并行录制 |
| 动画 | `src/render/Animation/` | 片段 / 骨架 / 采样 / 姿态 / 混合 / 调色板池 |
| 资产加载 | `src/render/Asset/` | OBJ / 蒙皮资产与缓存 |
| 关卡 | `src/render/Level/` | 关卡文本解析、装载与材质实例 |

---

## 三、能力矩阵

### 3.1 生命周期与帧
- 幂等初始化 / 关闭、失败逆序回退
- 每帧推进与像素回读（RGBA8 紧排）
- 窗口尺寸变更触发交换链重建，延迟销毁旧资源
- 全屏切换、DPI 缩放查询、帧等待同步
- 帧统计：主机 / GPU 耗时分段、绘制量、上传字节、采样数、剔除数、合批命中
- SSAA（1..4×）与 MSAA（2/4/8）可叠加；能力上限查询
- 管线缓存持久化与设备级缓存借用

### 3.2 网格
- 用户网格加载 / 卸载、实例化绘制、局部包围盒、顶点/索引数量查询
- 12 种程序化图元：三角形、立方体、球体、二十面体球、圆柱、圆环、圆锥、四棱锥、胶囊、平面、圆盘、细分平面

### 3.3 纹理与采样器
- 像素上传 / 文件加载 / 棋盘格 / 卸载；整幅与子区域读回
- 动态贴图子区域更新并自动重建 mip 链
- 寻址（重复 / 钳边 / 镜像）、mip 过滤、LOD 范围与偏置、各向异性
- 绑定纹理或把渲染目标当纹理

### 3.4 材质与管线
- 具名管线、材质（管线 + 纹理 + 混合档）、混合档（不透明 / 源 alpha / 加法）
- 静态合批（仅不透明项，相邻等价绘制项合并）
- 逐物体 PBR（粗糙度缩放 / 金属度覆盖）、反照率色调、自发光、自发光贴图、AO 贴图、金属度贴图
- UV 旋转、Alpha 裁剪
- 清漆层（F0 = 0.04 的独立 GGX 反射）
- 二次元：光照色阶量化、菲涅尔边缘光、暗部色调化、卡通高光阈值、反向外扩描边
- 材质位掩码 PBR 特性：多重散射补偿、Fresnel-roughness、各向异性、皮肤 SSS、布料 sheen、光泽度映射
- 逐材质色调算子：ACES / 胶片 / 指数 / 扩展 Reinhard / AgX，同帧可混用
- 场景管线变体：显式声明颜色格式 / 采样数 / 深度格式

### 3.5 光照与阴影
- 方向光、点光源（最多 8 盏）、聚光灯、环境光（半球混合）、补光
- 方向光阴影：分辨率 / 软度 / 强度 / 法线偏移 / 按需重绘 / 正交范围 / 1–3 级级联 / 接缝淡化
- 视锥剔除（整物体与逐实例），剔除计数可观测

### 3.6 场景效果与后处理
- 距离雾（起止距离 / 边界 / 指数平方 / 高度衰减）
- 3D LUT 色彩查找；SSAO；FXAA；深度描边；法线描边
- 色调映射（ACES / 指数 / Reinhard 等）
- 泛光（显式装配：3 个 16F 中间目标 + 提取 / 模糊 / 叠加三条管线）
- N 级后处理链（≤ 8 级，目标轮转），预设覆盖反色、亮度阈值、灰度、模糊、对比度、饱和度、暗角、锐化、色差、色调分离、胶片颗粒、像素化、色相旋转、曝光、伽马校正等

### 3.7 文字与原生 UI
- TTF 字体加载、中文字形惰性补烘、文字描边、文本测量与布局（对齐 / 换行宽度 / 行距 / 字距 / 首行缩进）
- 文本网格 LRU 缓存与命中统计
- 控件：面板、按钮、标签、文本框、复选框、滑动条、进度条、单选、开关、下拉框、列表、图片九宫格
- 布局：锚点、百分比、横纵流式、弹性权重、换行、交叉轴对齐、主轴分布、内外边距、脏标记
- 样式：主题色板、样式角色、不透明度、圆角、描边、嵌套裁剪、滚动容器与滚动条
- 交互：焦点导航、长按、双击、工具提示、文本框编辑（光标 / 选区 / 复制粘贴 / 输入法 / 多行）

### 3.8 粒子、动画与加速结构
- 粒子：CPU/GPU 模拟与绘制、事件化粒子系统
- 动画：片段 / 骨架 / 采样 / 姿态 / 混合 / 调色板池 / 门面，支持蒙皮
- 计算：Compute 管线、GPU 驱动剔除
- Cluster 光照分簇、HiZ 深度金字塔与遮挡测试
- 多线程：实例剔除 / 扫描 / 缓存回写按块并行，阈值可配

### 3.9 设备共享（2026-12-05）
- `Device_Core` 进程级共享：实例 / 调试信使 / 物理设备 / 逻辑设备 / 图形与呈现队列 / 能力上限 / 设备级管线缓存
- `Device_Context` 双所有权：共享注册表 + pin 计数；兼容校验失败自动退回独占
- 公共面 `device_shared_pin` / `device_shared_unpin` / `device_shared_create_count`
- 最后一个持有者释放时按「管线缓存 → 逻辑设备 → 调试信使 → 实例」逆序销毁
- `Renderer_Config.device_shared` 默认开启

---

## 四、目录结构

```text
EngineRenderer/
├── CMakeLists.txt
├── CMakePresets.json
├── 源文件列表.cmake
├── assets/shaders/         # GLSL → SPIR-V（约 84 份）
├── cmake/对外接口.cmake    # 对外面（公共头 SDL/Vulkan-free）
├── common/                 # 预编译头与公共工具
├── external/               # SDL3 / Vulkan / VMA（私有依赖）
├── src/render/             # 渲染源码（见「模块职责一览」）
├── tests/                  # 渲染层用例（独立测试工程，约 204 份源文件）
└── out/build/x64-{Debug,Release}/
```

---

## 五、对外接口契约

- 公共主头包含闭包零 SDL / Vulkan / VMA，应用层只需包含门面头。
- 三层对外面变量前缀 `BYJY_RENDERER_*`；渲染层不向下层传递 SDL / Vulkan 包含根。
- 应用层只链接已构建的 `EngineRenderer.lib` 与合并头快照，不编译渲染层源码。

---

## 六、构建

### 6.1 前置

按 Foundation → System → Renderer 顺序构建静态库：

```powershell
cd Engine/EngineFoundation
cmake --preset x64-Debug
cmake --build --preset build-Debug

cd ../EngineSystem
cmake --preset x64-Debug
cmake --build --preset build-Debug

cd ../EngineRenderer
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

Release 换 `x64-Release` / `build-Release`。

### 6.2 产物

- `out/build/<配置>/lib/EngineRenderer.lib`
- 头快照：`out/build/<配置>/include/Engine/EngineRenderer/...`
- 着色器：`assets/shaders/*.vert|frag` 经 glslc 编译为 SPIR-V
- 本层构建成功后发布版本缓存，供应用层按同版次编译

### 6.3 版本锁

全链共享 `Engine/版本锁.cmake`；2026-12-05 版次为 Debug `1c9ff0f2b28c` / Release `2d6d2d303551`（以文件为准）。锁值由工作站 `升级测试锁.ps1` 写入。

### 6.4 环境注意

1. 配置期使用 UTF-8 代码页（`chcp 65001`），且在进入 VS 开发人员环境之后。
2. `TMP` / `TEMP` 必须为纯 ASCII 路径，否则 `D8050`。
3. 中文对象名链接由 `cmake/link_rsp_bom.ps1` 补 UTF-8 BOM。
4. Debug / Release 主工程输出同名，切换配置前先删除旧 exe。

---

## 七、测试

| 项目 | 内容 |
| --- | --- |
| 工程 | `tests/`，独立 CMake，googletest |
| 产物 | `tests/EngineRendererTests.exe` |
| 规模 | 约 204 份用例源文件 |
| 用例数 | Release / Debug 各 **1220 例全部通过** |
| 耗时 | 单进程约 212s；3 分片并行约 94s |
| 资源 | 配置期从本层构建树拷贝 SPIR-V 到测试工程根 |
| 设备 | 套件级 `Shared_Device_Listener` pin / unpin，结束时打印设备核心创建次数 |

分片并行脚本：工作站 `工具/并行跑渲染测试.ps1`（LPT 分片、多进程、Fast/Slow/All 分层）。

---

## 八、文档

- 完整模块架构：工作站 `Doc` 分支 `项目导航合集/main/` 下 `模块架构/Renderer/`（23 份）。
- 渲染能力逐轮清单：`自主迭代合集/渲染核心/深研计划合集/参考/渲染层能力汇总.md`。
- 测试用例说明：`模块架构/Test/单元测试-渲染.md`。

## 九、许可

见仓库 `LICENSE`。