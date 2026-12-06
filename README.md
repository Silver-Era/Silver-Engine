# EngineRendererTest · 渲染层用例工程

> 个人仓库：`yuxingyuzhong/SilverEra-Renderer`　分支：`EngineRendererTest`

渲染层（`EngineRenderer`）的单元测试工程。基于 **googletest**，直接包含本层私有头，链接已构建的 Foundation / System / Renderer 静态库，验证渲染核心的对外行为与关键算法边界。

---

## 一、工程结构

```text
tests/
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore              # 排除 out/、shaders/、*.exe、*.pdb、*.ilk、*.obj、*.lib、*.exp
├── entry/
│   └── 薄入口.cpp          # gtest 主入口 + 套件级设备 pin/unpin
├── src/                    # 约 203 份用例源文件
│   ├── 渲染初始化测试.cpp
│   ├── 渲染可见窗口测试.cpp
│   ├── 渲染帧测试.cpp
│   ├── 渲染相机测试.cpp
│   ├── 渲染着色器校验测试.cpp
│   ├── 渲染网格纹理测试.cpp
│   ├── 渲染像素回读测试.cpp
│   ├── 渲染混合测试.cpp
│   ├── 渲染实例化测试.cpp
│   ├── 纹理解码测试.cpp
│   ├── 纹理Mipmap测试.cpp
│   ├── 渲染多管线测试.cpp
│   ├── 渲染离屏目标测试.cpp
│   ├── 渲染文字测试.cpp
│   ├── 渲染文字布局测试.cpp
│   ├── 渲染采样器各向异性测试.cpp
│   ├── 渲染交换链重建测试.cpp
│   ├── 渲染同帧后处理测试.cpp
│   ├── 渲染中文字形测试.cpp
│   ├── 渲染材质测试.cpp
│   ├── 渲染帧统计测试.cpp
│   ├── 渲染GPU耗时测试.cpp
│   ├── 渲染场景数据测试.cpp
│   ├── 渲染后处理链测试.cpp
│   ├── 渲染PBR参数测试.cpp
│   ├── 渲染环境数据测试.cpp
│   ├── 渲染Cluster*测试.cpp
│   ├── 渲染HiZ*测试.cpp
│   ├── 渲染GPU驱动*测试.cpp
│   ├── 渲染关卡测试.cpp
│   ├── 渲染粒子*测试.cpp
│   ├── 渲染光照*测试.cpp
│   ├── 渲染聚光阴影*测试.cpp
│   ├── UI*测试.cpp
│   ├── 注册锚.cpp
│   └── 测试辅助/           # 公共夹具、契约常量、像素指标
└── third_party/googletest/
```

---

## 二、用例覆盖

| 域 | 内容 |
| --- | --- |
| 帧与生命周期 | 初始化 / 销毁、帧推进、帧统计、GPU 耗时、回读、窗口尺寸、交换链重建、全屏、SSAA / MSAA |
| 网格与纹理 | 12 种程序化图元、实例化、局部包围盒、纹理解码、mipmap、采样器各向异性、动态贴图更新 |
| 材质与管线 | 混合、多管线、材质实例、清漆层、PBR 参数、环境数据、逐材质色调算子 |
| 光照与阴影 | 方向光 / 点光 / 聚光、聚光阴影质量与开关、PBR 光照、场景数据 |
| 后处理 | 后处理链基础、HDR 基础、编号通道、泛光链、HDR 组合、色彩与 UI、预设串联 |
| 文字与 UI | 文字渲染、文字布局、中文字形、控件树、事件桥、UI 局域网 |
| 粒子与动画 | 粒子基础与模拟、力场与碰撞、容量与统计、常驻与绘制、路径与软粒子、动画片段 / 姿态 / 混合 |
| 加速结构 | Cluster 记录 / 分簇 / 缓冲 / 大场景、HiZ 金字塔 / 遮挡 / 开关、GPU 驱动包围体 / 剔除 |
| 关卡 | 关卡文本、材质实例渲染、聚光阴影、多盏聚光、装载 |
| 设备 | 共享设备、设备核心创建计数 |

---

## 三、构建

### 3.1 前置

按 Foundation → System → Renderer 顺序构建对应配置静态库。

### 3.2 构建

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineRendererTests.exe` 落在本工程根目录：用例按「可执行文件目录 / shaders」解析资源，不能改输出目录。
- 配置期把渲染层构建树的 SPIR-V 拷贝到本工程根 `shaders/`，保证与所链静态库同版次。
- 改 `.frag` 后必须重新配置测试工程，否则仍用旧 `.spv`。
- 中文对象名链接由 `cmake/link_rsp_bom.ps1` 补 UTF-8 BOM。

---

## 四、运行

```powershell
.\EngineRendererTests.exe
.\EngineRendererTests.exe --gtest_filter=渲染Cluster*
.\EngineRendererTests.exe --gtest_filter=Renderer_Post_Chain_Test.*
```

- 规模：**1220 例**；Release 单进程约 212s，3 分片并行约 94s。
- 设备共享：入口挂 `Shared_Device_Listener`，套件开始 / 结束 pin / unpin 同一 `Device_Core`；结束时打印设备核心创建次数（改造前每例一次）。
- 帧时间敏感用例采用多帧中位数取样，排除偶发离群帧。

### 分片并行

工作站脚本 `工具/并行跑渲染测试.ps1`：按套件耗时 LPT 分片、多进程并发，`-Tier Fast/Slow/All` 选择快慢分层。

---

## 五、用例约束

- 可包含渲染层私有头；公共头保持 SDL / Vulkan-free。
- 不得断言非公开内部实现的硬编码偏移或固定数值；计数与容量通过公开查询接口获取（如 `cluster_grid_get` 三轴乘积、`light_record_count` 基线差值）。
- 单文件不超过 800 行，按功能域拆分，公共夹具收容到 `<域>测试辅助.h`。
- 窗口 / 像素 / 标准几何辅助统一复用公共薄包装，禁止重复实现。
- 测试临时文件使用 exe 目录的绝对路径读写。

---

## 六、文档

用例正文与夹具说明见工作站 `Doc` 分支 `模块架构/Test/单元测试-渲染.md`。

---

## 八、2026-12 变更

- **命名空间**：`engine` → `SilverEngine`。
- **SDL3 头路径改指系统层**（`EngineSDL3`），平台窗口访问与输入扩展头路径同步适配。
- **新增 / 调整用例**：输入聚合用例、用户界面闭环用例；UI 事件桥用例迁移到 `Event_Identity` 字段访问；输入桥用例拆分。
- **规模**：用例源文件约 203 份。
- **仓库卫生**：忽略 `.vs` 临时目录。

## 七、相关仓库

- 渲染层源码：本仓库 `main`
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester