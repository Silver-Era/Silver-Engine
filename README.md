# EngineRendererTest · 渲染层用例工程

> 仓：`Silver-Era/Silver-Engine`　分支：`EngineRendererTest`

渲染层（`EngineRender` 分支）的单元测试工程。基于 **googletest**，直接包含本层私有头，链接已构建的 Foundation / System / Renderer 静态库，验证渲染核心的对外行为与关键算法边界。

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
│   ├── 渲染初始化 / 可见窗口 / 帧 / 相机 / 着色器校验
│   ├── 网格纹理 / 像素回读 / 混合 / 实例化 / 纹理解码 / mipmap
│   ├── 多管线 / 离屏目标 / 文字 / 文字布局 / 中文字形 / 采样器各向异性
│   ├── 交换链重建 / 同帧后处理 / 后处理链 / 材质 / 帧统计 / GPU 耗时
│   ├── 场景数据 / PBR 参数 / 环境数据 / 光照 / 聚光阴影 / 关卡
│   ├── Cluster / HiZ / GPU 驱动 / 粒子 / 输入聚合 / 用户界面闭环
│   ├── 注册锚.cpp
│   └── 测试辅助/           # 公共夹具、契约常量、像素指标
└── third_party/googletest/
```

---

## 二、用例覆盖

| 域 | 内容 |
| --- | --- |
| 帧与生命周期 | 初始化 / 销毁、帧推进、帧统计、GPU 耗时、回读、窗口尺寸、交换链重建、全屏、SSAA / MSAA |
| 网格与纹理 | 12 种程序化图元、实例化、包围盒、纹理解码、mipmap、各向异性、动态贴图 |
| 材质与管线 | 混合、多管线、材质实例、清漆、PBR 参数、环境数据、逐材质色调算子 |
| 光照与阴影 | 方向光 / 点光 / 聚光、聚光阴影质量与开关、场景数据 |
| 后处理 | 链基础、HDR 基础、编号通道、泛光链、HDR 组合、色彩与 UI、预设串联 |
| 文字与 UI | 文字渲染与布局、中文字形、控件树、事件桥、UI 局域网、输入聚合、用户界面闭环 |
| 粒子与动画 | 粒子模拟 / 力场 / 容量 / 绘制 / 软粒子、动画片段 / 姿态 / 混合 |
| 加速结构 | Cluster、HiZ、GPU 驱动包围体与剔除 |
| 关卡 | 关卡文本、材质实例、聚光阴影、多盏聚光、装载 |
| 设备 | 共享设备、设备核心创建计数 |

---

## 三、构建

### 3.1 前置

按 Foundation → System → Renderer 顺序构建对应配置静态库（System 需产出 `EngineSDL3.lib`）。

### 3.2 构建

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineRendererTests.exe` 落在本工程根目录：用例按「可执行文件目录 / shaders」解析资源，不能改输出目录。
- 配置期把渲染层构建树的 SPIR-V 拷贝到本工程根 `shaders/`，保证与所链静态库同版次；改 `.frag` 后必须重新配置。
- 中文对象名链接由 `cmake/link_rsp_bom.ps1` 补 UTF-8 BOM。
- MSVC 选项 `/WX- /utf-8 /MP`。

---

## 四、运行

```powershell
.\EngineRendererTests.exe
.\EngineRendererTests.exe --gtest_filter=渲染Cluster*
.\EngineRendererTests.exe --gtest_filter=Renderer_Post_Chain_Test.*
```

- 规模：约 **1220 例**；Release 单进程约 212s，3 分片并行约 94s。
- 设备共享：入口挂 `Shared_Device_Listener`，套件开始 / 结束 pin / unpin 同一 `Device_Core`，结束时打印设备核心创建次数。
- 帧时间敏感用例采用多帧中位数取样，排除偶发离群帧。

### 分片并行

工作站脚本 `工具/并行跑渲染测试.ps1`：按套件耗时 LPT 分片、多进程并发，`-Tier Fast/Slow/All` 选择快慢分层。

---

## 五、用例约束

- 可包含渲染层私有头；公共头保持 Vulkan-free。
- 不得断言非公开内部实现的硬编码偏移或固定数值；计数与容量通过公开查询接口获取。
- 单文件不超过 800 行，按功能域拆分。
- 公共夹具收容到 `<域>测试辅助.h`，禁止复制实现。
- 测试临时文件使用 exe 目录绝对路径读写。

---

## 六、相关仓库

- 被测层：本仓 `EngineRender` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 工作站文档：本仓 `Doc` 分支

## 七、许可

许可随项目根 `LICENSE`。