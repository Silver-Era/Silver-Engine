# EngineRendererTest · 渲染层用例工程

> 个人仓库：`yuxingyuzhong/SilverEra-Renderer`　分支：`EngineRendererTest`

渲染层（`EngineRenderer`）的单元测试工程。基于 **googletest**，直接包含本层私有头并链接已构建的 Foundation / System / Renderer 静态库，覆盖渲染核心的对外行为与关键算法边界。

---

## 一、工程结构

```text
tests/
├── CMakeLists.txt
├── CMakePresets.json
├── .gitignore           # 排除 out/、shaders/、*.exe、*.pdb、*.ilk、*.obj、*.lib
├── entry/
│   └── 薄入口.cpp       # gtest 主入口与套件级设备 pin/unpin
├── src/                 # 约 204 份用例源文件
│   ├── 渲染*测试.cpp
│   ├── UI*测试.cpp
│   ├── 注册锚.cpp
│   └── ...
└── third_party/
    └── googletest/      # 测试专用副本
```

---

## 二、用例覆盖

按功能域组织，主要包括：

| 域 | 代表用例 |
| --- | --- |
| 帧与生命周期 | 帧统计、回读、窗口尺寸、全屏、SSAA/MSAA |
| 网格与纹理 | 程序化图元、实例化、纹理采样器、动态贴图更新 |
| 材质与管线 | PBR 特性、色调算子、清漆层、描边、材质实例 |
| 光照与阴影 | 点光/聚光、级联阴影、阴影按需重绘 |
| 后处理 | 后处理链、泛光预设、色彩校正、色调映射、SSAO、FXAA |
| 文字与 UI | 字体图集、文本布局、控件树、事件桥、UI 局域网 |
| 粒子与动画 | 粒子系统、动画片段/姿态/混合 |
| 加速结构 | Cluster、HiZ、GPU 驱动剔除 |
| 设备 | 设备共享、设备核心创建计数 |

---

## 三、构建

前置：按 Foundation → System → Renderer 顺序构建对应配置的静态库。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物 `EngineRendererTests.exe` 落在本工程根目录（用例按「可执行文件目录 / shaders」解析资源，故不能改输出目录）。
- 配置期把本层构建树的 SPIR-V 拷贝到本工程根 `shaders/`，保证与所链静态库同版次。
- 中文对象名链接由 `link_rsp_bom.ps1` 补 UTF-8 BOM。

---

## 四、运行

```powershell
.\EngineRendererTests.exe
.\EngineRendererTests.exe --gtest_filter=渲染Cluster*:渲染HiZ*
```

- 规模：**1220 例**，Release 单进程约 212s；3 分片并行约 94s。
- 设备共享：入口在套件开始 / 结束 pin / unpin 同一 `Device_Core`，结束时打印设备核心创建次数。
- 部分用例对帧时间敏感，采用多帧中位数取样以排除偶发离群帧。

### 分片并行

工作站脚本 `工具/并行跑渲染测试.ps1` 按套件耗时 LPT 分片、多进程并发，支持 `-Tier Fast/Slow/All`。

---

## 五、边界

- 用例可包含渲染层私有头；不引入 SDL3 / Vulkan / VMA 的公共头污染。
- 不得断言非公开内部实现的硬编码偏移或固定数值；计数与容量一律通过公开查询接口获取。
- 单文件长度不超过 800 行，按功能域拆分。

---

## 六、相关仓库

- 渲染层源码：本仓库 `main` 分支
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine