# =============================================================================
# EngineSystem —— 对外接口（对外自描述）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineSystem/cmake/对外接口.cmake
#
# 作用
#     声明「本层向上层提供什么」。上层通过本文件读取本层对外面，据此建立
#     IMPORTED 静态库目标（不使用 add_subdirectory 回退编源码）。
#
# 契约（变量名与含义是层间契约的一部分，改名必须同步上层）
#     BYJY_<P>_OUT_LIB    本层静态库名（多个用分号分隔）；不产出库时留空
#     BYJY_<P>_OUT_LIBDIR 与 OUT_LIB 一一对应的「该库所在层目录」
#     BYJY_<P>_OUT_INC    使用本层公共头文件所需的包含目录
#     BYJY_<P>_OUT_DEF    使用本层公共头文件所需的编译定义
#     BYJY_<P>_OUT_LINK   本层对外传递的第三方库（文件路径）
#     BYJY_<P>_OUT_SYS    本层对外传递的系统库
#     本层前缀 <P> = ENGINE_SYSTEM
#
# 并入下层
#     本层依赖 EngineFoundation，因此本层对外面 = 本层自有面 + EngineFoundation 对外面。
#     并入方式就是下面这一句 include：它把 EngineFoundation 的 BYJY_ENGINE_FOUNDATION_OUT_*
#     赋值进来，本层再在自己的列表里直接引用。纯数据赋值，重复 include 无副作用。
#
# 包含目录
#     本层公共头不暴露 bullet3 / SDL3 类型：第三方类型只出现在 backend/内部头与实现文件，
#     公共头闭包不含第三方头。
#     bullet3 / SDL3 因此是本层私有编译依赖，由 CMakeLists 的 PRIVATE 包含根提供，
#     不进 BYJY_ENGINE_SYSTEM_OUT_INC。
#     上层（渲染层 / 未来音频层）若需在**实现文件**中使用 SDL3，可读取
#     BYJY_ENGINE_SYSTEM_IMPL_INC（只给实现编译，禁止进入公共头）。
#     本层不再声明自身层根/src 两个条目：项目内部一律写「项目根相对全路径」
#       （Engine/EngineSystem/src/...），由 EngineFoundation 对外面首项「项目根」统一解析。
# =============================================================================

include("${CMAKE_CURRENT_LIST_DIR}/../../EngineFoundation/cmake/对外接口.cmake")

get_filename_component(BYJY_ENGINE_SYSTEM_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(BYJY_ENGINE_SYSTEM_OUT_LIB "EngineSystem")
set(BYJY_ENGINE_SYSTEM_OUT_LIBDIR "${BYJY_ENGINE_SYSTEM_ROOT}")

# ---------- bullet3 ---------- 碰撞检测库（本层私有）
# 位置：Engine/EngineSystem/external/bullet3/（本层 external/ 下）
# 仅供本层源码与层内测试编译使用；不进 BYJY_ENGINE_SYSTEM_OUT_INC。
set(BULLET_ROOT "${BYJY_ENGINE_SYSTEM_ROOT}/external/bullet3/src")

# ---------- SDL3 ---------- 平台窗口 / 输入 / 音频底座（本层私有实现）
# 位置：Engine/EngineSystem/external/SDL3/
# 编译产物：EngineSDL3.lib（与 EngineSystem.lib 同目录）
# 头文件只通过 IMPL_INC 提供给上层实现文件；公共头闭包保持零 SDL。
set(BYJY_ENGINE_SYSTEM_SDL3_ROOT "${BYJY_ENGINE_SYSTEM_ROOT}/external/SDL3")
set(BYJY_ENGINE_SYSTEM_IMPL_INC
    "${BYJY_ENGINE_SYSTEM_SDL3_ROOT}/include"
    "${BYJY_ENGINE_SYSTEM_SDL3_ROOT}/include/build_config"
    "${BYJY_ENGINE_SYSTEM_SDL3_ROOT}/src"
)

set(BYJY_ENGINE_SYSTEM_OUT_INC
    ${BYJY_ENGINE_FOUNDATION_OUT_INC}
)

set(BYJY_ENGINE_SYSTEM_OUT_DEF  "${BYJY_ENGINE_FOUNDATION_OUT_DEF}")
# 注意：必须带引号。Foundation 的 OUT_LINK / OUT_SYS 为空串，若写成
# `set(X ${Y})`，CMake 在 Y 为空时会**取消定义** X，导致上层 byjy_jieru_xiaceng()
# 读不到契约变量（渲染层接入系统层对外面时即会踩到）。
set(BYJY_ENGINE_SYSTEM_OUT_LINK "${BYJY_ENGINE_FOUNDATION_OUT_LINK}")
# 本层私有第三方静态库（相对本层库所在目录；构建树 lib/ 与版本缓存 lib/ 通用）
set(BYJY_ENGINE_SYSTEM_OUT_LINK_REL "EngineBullet3.lib;EngineSDL3.lib")
# 系统库：SDL3 在 Windows 上的额外依赖与窗口 / 图形基础库，由本层统一代持
set(BYJY_ENGINE_SYSTEM_OUT_SYS "${BYJY_ENGINE_FOUNDATION_OUT_SYS}")
list(APPEND BYJY_ENGINE_SYSTEM_OUT_SYS
    user32
    gdi32
    shell32
    setupapi
    winmm
    imm32
    version
    ole32
    oleaut32
    advapi32
    uuid
)

# 备注：本层 external/ 的现状
#     第三方采用「显式登记制」：只有 CMakeLists 的第三方登记区明确登记过的目录
#     才会参与编译；未登记目录不扫描、不编译、不参与版次锚点哈希。
#     当前登记项：bullet3（EngineBullet3.lib）、SDL3（EngineSDL3.lib）。
#     注意：external 下的第三方源码不再整目录编入 EngineSystem.lib —— 每个第三方
#     独立成目标（bullet3 / SDL3），引擎代码改动不会连带重编第三方。