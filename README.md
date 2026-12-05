# EngineRendererTest · 渲染层用例工程

> 仓：`Silver-Era/Silver-Engine`　分支：`EngineRendererTest`

渲染层（`EngineRenderer`）的单元测试工程，与个人仓库 `yuxingyuzhong/SilverEra-Renderer` 的 `EngineRendererTest` 分支同源。基于 **googletest**，直接包含本层私有头，链接已构建的 Foundation / System / Renderer 静态库。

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
└── third_party/
    └── googletest/
```

---

## 二、覆盖范围

| 域 | 内容 |
| --- | --- |
| 帧与生命周期 | 帧统计、回读、窗口、全屏、SSAA / MSAA |
| 网格与纹理 | 程序化图元、实例化、采样器、动态贴图 |
| 材质与管线 | PBR 特性、色调算子、清漆、描边 |
| 光照与阴影 | 点光 / 聚光、级联阴影、按需重绘 |
| 后处理 | 后处理链、泛光预设、色彩校正、SSAO、FXAA |
| 文字与 UI | 字体图集、文本布局、控件树、事件桥 |
| 粒子与动画 | 粒子模拟、动画片段 / 姿态 / 混合 |
| 加速结构 | Cluster、HiZ、GPU 驱动剔除 |
| 设备 | 共享设备、设备核心创建计数 |

---

## 三、构建

前置：按 Foundation → System → Renderer 顺序构建对应配置静态库。

```powershell
cmake --preset x64-Debug
cmake --build --preset build-Debug
```

- 产物落在本工程根（用例按 exe 目录解析 `shaders/`）。
- 配置期从渲染层构建树拷贝 SPIR-V 到本工程根，保证同版次。
- 中文对象名链接由 `link_rsp_bom.ps1` 补 BOM。

---

## 四、运行

```powershell
.\EngineRendererTests.exe
.\EngineRendererTests.exe --gtest_filter=渲染Cluster*
```

- 规模约 **1220 例**；Release 单进程约 212s，3 分片并行约 94s。
- 套件开始 / 结束 pin / unpin 同一 `Device_Core`，结束时打印设备核心创建次数。
- 帧时间敏感用例采用多帧中位数取样。

---

## 五、用例约束

- 可包含渲染层私有头；公共头保持 SDL / Vulkan-free
- 不断言非公开内部实现的硬编码偏移或固定数值
- 单文件不超过 800 行，按功能域拆分
- 公共夹具收容到对应测试辅助头，禁止复制实现

---

## 六、相关仓库

- 渲染层源码：https://github.com/yuxingyuzhong/SilverEra-Renderer
- 引擎总仓：https://github.com/Silver-Era/Silver-Engine
- 测试编排：https://github.com/Silver-Era/Silver-Tester