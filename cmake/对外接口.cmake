# =============================================================================
# Renderer —— 对外接口（对外自描述）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineRenderer/cmake/对外接口.cmake
#
# 作用
#     声明「渲染层向上层提供什么」。上层通过本文件读取本层对外面，据此建立
#     IMPORTED 静态库目标（不使用 add_subdirectory 回退编源码）。
#
# 契约（变量名与含义是层间契约的一部分，改名必须同步上层）
#     BYJY_<P>_OUT_LIB    本层静态库名（多个用分号分隔）；不产出库时留空
#     BYJY_<P>_OUT_LIBDIR 与 OUT_LIB 一一对应的「该库所在层目录」
#     BYJY_<P>_OUT_INC    使用本层公共头文件所需的包含目录
#     BYJY_<P>_OUT_DEF    使用本层公共头文件所需的编译定义
#     BYJY_<P>_OUT_LINK   本层对外传递的第三方库（文件路径）
#     BYJY_<P>_OUT_SYS    本层对外传递的系统库
#     本层前缀 <P> = RENDERER
#
# 并入下层 —— 直接并入 EngineSystem，而不是 Engine 聚合面
#     本层对外面 = 本层自有面 + EngineSystem 对外面（后者又已并入 EngineFoundation 对外面）。
#     并入方式就是下面第一句 include：它把 BYJY_ENGINE_SYSTEM_* 与 BYJY_ENGINE_FOUNDATION_*
#     赋值进来，本层再在自己的列表里直接引用。纯数据赋值，重复 include 无副作用。
#
#     依赖方向：EngineFoundation → EngineSystem → EngineRenderer → 应用层。
#     渲染层需要系统层的「场景中立数据」（关卡数据 / 场景清单 / 相机光照雾纯数据类型与
#     文本解析），故接入系统层对外面；系统层不引用渲染层任何头或符号，方向单向。
#     不接 Engine 聚合面：聚合面会把「渲染层根本不需要的东西」也挂成硬依赖。
#
# 包含目录
#     本层自有包含由「项目根」统一承担（项目内部一律写项目根相对全路径：
#     Engine/EngineRenderer/...），它已在 EngineSystem（及 EngineFoundation）对外面的首项里，
#     故此处只承接即可。
#     渲染核心只提供原生 UI（Ui_Context）：不再向任何外部 UI 框架提供集成通道。
#     Vulkan SDK / VMA 为本层私有实现依赖，不进 BYJY_RENDERER_OUT_INC；
#     SDL3 已下沉到 EngineSystem：头文件经 BYJY_ENGINE_SYSTEM_IMPL_INC 提供，
#     产物 EngineSDL3.lib 由系统层对外面传递。公共主头保持零 Vulkan / SDL 类型。
#
# 私有包含根（对外面的「补集」，本层源码注释中「见 cmake/对外接口.cmake 的私有包含根」即指本节）
#     下面这些目录只对「本层自身编译」可见，由 Engine/EngineRenderer/CMakeLists.txt 的
#     target_include_directories(... PRIVATE ...) 段声明，不进 BYJY_RENDERER_OUT_INC，
#     因此层外拿不到它们：
#       Vulkan SDK 的 Include           Vulkan 公共头
#       SDL3/include, SDL3/include/build_config   SDL3 公共头
#       SDL3/src                        SDL3 内部头（仅本层个别实现用到）
#       external/VulkanMemoryAllocator/include   VMA 头（vk_mem_alloc.h）
#       external/                       第三方顶层（含 glm）
#     声明落点见 Engine/EngineRenderer/CMakeLists.txt 的 PRIVATE 段。
#
# 链接与系统库
#     EngineRenderer 内含本层渲染代码与 VMA 的符号，最终链接方（Test 层的
#     EngineTests.exe）必须一并带上：
#       - Lib/vulkan-1.lib        本层直接调用 Vulkan 入口点
#     SDL3 及其 Win32 依赖已由 EngineSystem 对外面统一传递，本层不重复声明。
# =============================================================================

include("${CMAKE_CURRENT_LIST_DIR}/../../EngineSystem/cmake/对外接口.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/VulkanSDK探测.cmake")

get_filename_component(BYJY_RENDERER_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(BYJY_RENDERER_OUT_LIB "EngineRenderer")
set(BYJY_RENDERER_OUT_LIBDIR "${BYJY_RENDERER_ROOT}")

set(BYJY_RENDERER_OUT_INC
    ${BYJY_ENGINE_SYSTEM_OUT_INC}
)

set(BYJY_RENDERER_OUT_DEF  "${BYJY_ENGINE_SYSTEM_OUT_DEF}")

set(BYJY_RENDERER_OUT_LINK
    ${BYJY_ENGINE_SYSTEM_OUT_LINK}
    "${BYJY_VULKAN_LIB}"
)
# 层内私有第三方静态库：本层已无（SDL3 已下沉到 EngineSystem）。
# 注意：System 的 EngineBullet3.lib / EngineSDL3.lib 由其自己的 OUT_LINK_REL 解析，
# 基准是 System 的库目录；不能在这里重复声明（否则会指向不存在的路径）。
# =============================================================================
# 系统库：直接继承系统层（含 SDL3 的 Win32 依赖），保持单一来源。
set(BYJY_RENDERER_OUT_SYS "${BYJY_ENGINE_SYSTEM_OUT_SYS}")
