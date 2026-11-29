# =============================================================================
# 生成引擎层包配置（find_package 原型，cmake -P 运行）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineFoundation/cmake/生成包配置.cmake
#
# 产物
#   <PKG_DIR>/<LAYER>Config.cmake
#
# 参数
#   LAYER         层名（EngineFoundation / EngineSystem / EngineRenderer）
#   PKG_DIR       包目录（.../lib/cmake/<LAYER>）
#   CONFIG        构建配置（Ninja 下为 Debug / Release）
#   LIB_NAME      静态库名；缺省 = LAYER
#   DEPS          依赖层名列表（分号分隔），生成 find_dependency()
#   INCLUDE_EXTRA 头快照之外的包含目录（第三方头，分号分隔）
#   LINK_LIBS     额外链接库文件（如 vulkan-1.lib，分号分隔）
#   SYS_LIBS      系统库（分号分隔）
#   SHADER_REL    可选的着色器目录（相对包根），用于导出 <LAYER>_SHADER_DIR
#   ANCHOR_REL    版次锚点头相对快照根；缺省 Engine/<LAYER>/版本锚点.h
#
# 要点
#   1) 路径全部相对包根（Config 所在目录上溯三级），同一份 Config 在
#      「构建树」与「版本缓存条目」两种布局下都能用：
#        构建树：<build>/lib/cmake/<LAYER>/<LAYER>Config.cmake
#        缓存  ：<缓存>/<LAYER>/x64-<配置>/<哈希>/lib/cmake/<LAYER>/...
#   2) 导入目标名为 <LAYER>::<LAYER>；
#   3) 包含目录只给头快照根 + 层专属第三方目录，不给项目根；
#   4) 版次锚点仍按 MSVC /FI、GCC -include 注入；
#   5) 依赖通过 find_dependency() 传递，保证下层包已先被找到。
#
# 原型限制
#   仅覆盖单配置布局（Ninja 双树）；多配置生成器（VS）需要按配置分目录。
#   第三方头仍引用源码树绝对路径，正式版应随包分发或单独做依赖包。
# =============================================================================

if(NOT LAYER OR NOT PKG_DIR OR NOT CONFIG)
    message(FATAL_ERROR "生成包配置：缺少参数 LAYER / PKG_DIR / CONFIG")
endif()

if(NOT LIB_NAME)
    set(LIB_NAME "${LAYER}")
endif()
if(NOT ANCHOR_REL)
    set(ANCHOR_REL "Engine/${LAYER}/版本锚点.h")
endif()
if(NOT TARGET_NAME)
    set(TARGET_NAME "${LAYER}::${LAYER}")
endif()

file(TO_CMAKE_PATH "${PKG_DIR}" PKG_DIR)

set(CONFIG_UPPER "")
string(TOUPPER "${CONFIG}" CONFIG_UPPER)

# 依赖：find_dependency 行 + 链接目标列表
set(DEP_FIND "")
set(DEP_TARGETS "")
foreach(_dep IN LISTS DEPS)
    string(APPEND DEP_FIND "find_dependency(${_dep} CONFIG)\n")
    list(APPEND DEP_TARGETS "${_dep}::${_dep}")
endforeach()

# 链接项：依赖目标 + 额外库 + 系统库
set(LINK_TARGETS "${DEP_TARGETS}")
foreach(_item IN LISTS LINK_LIBS SYS_LIBS)
    list(APPEND LINK_TARGETS "${_item}")
endforeach()

file(MAKE_DIRECTORY "${PKG_DIR}")

set(_template [=[# =============================================================================
# @LAYER@ 包配置（构建期生成物，勿手改）
# 由 Engine/EngineFoundation/cmake/生成包配置.cmake 生成
# =============================================================================

if(TARGET @TARGET_NAME@)
    return()
endif()

include(CMakeFindDependencyMacro)
@DEP_FIND@
# 包根：<包根>/lib/cmake/@LAYER@ → 上溯三级
get_filename_component(_byjy_pkg_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

set(_byjy_lib "${_byjy_pkg_root}/lib/@LIB_NAME@.lib")
set(_byjy_inc "${_byjy_pkg_root}/include")
set(_byjy_anchor "${_byjy_inc}/@ANCHOR_REL@")

add_library(@TARGET_NAME@ STATIC IMPORTED)
set_target_properties(@TARGET_NAME@ PROPERTIES
    IMPORTED_CONFIGURATIONS "@CONFIG_UPPER@"
    IMPORTED_LOCATION "${_byjy_lib}"
    IMPORTED_LOCATION_@CONFIG_UPPER@ "${_byjy_lib}"
    INTERFACE_INCLUDE_DIRECTORIES "${_byjy_inc};@INCLUDE_EXTRA@"
    INTERFACE_LINK_LIBRARIES "@LINK_TARGETS@"
)

# 版次锚点：每个消费 TU 强制前置包含，头库错配即链接期 LNK2019
if(EXISTS "${_byjy_anchor}")
    if(MSVC)
        set_property(TARGET @TARGET_NAME@ APPEND PROPERTY
            INTERFACE_COMPILE_OPTIONS "/FI${_byjy_anchor}")
    else()
        set_property(TARGET @TARGET_NAME@ APPEND PROPERTY
            INTERFACE_COMPILE_OPTIONS "-include" "${_byjy_anchor}")
    endif()
else()
    message(WARNING "@LAYER@ 包配置：缺少版次锚点头 ${_byjy_anchor}")
endif()

# 可选：本层运行期资源目录（如渲染层 shaders）
if(NOT "@SHADER_REL@" STREQUAL "")
    set(@LAYER@_SHADER_DIR "${_byjy_pkg_root}/@SHADER_REL@")
endif()
]=])

string(CONFIGURE "${_template}" _config_text @ONLY)
file(WRITE "${PKG_DIR}/${LAYER}Config.cmake" "${_config_text}")

message(STATUS "包配置已生成：${PKG_DIR}/${LAYER}Config.cmake（${CONFIG}）")
