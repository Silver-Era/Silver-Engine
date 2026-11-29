# =============================================================================
# 生成 Engine 聚合层包配置（find_package 原型，cmake -P 运行）
# -----------------------------------------------------------------------------
# 位置：Engine/cmake/生成聚合包配置.cmake
#
# 产物
#   <PKG_DIR>/EngineConfig.cmake
#
# 作用
#   聚合层不产出静态库，只生成一个转发用的 INTERFACE 导入目标：
#       Engine::Engine  →  EngineSystem::EngineSystem;EngineFoundation::EngineFoundation
#   消费方写 find_package(Engine CONFIG REQUIRED) 后链接 Engine::Engine 即可，
#   不必知道底层是两个库、也不必关心链接顺序。
#
# 参数
#   PKG_DIR      包目录（<构建树>/lib/cmake/Engine）
#   DEPS         依赖层名列表（分号分隔）；每项生成 find_dependency()
#   TARGET_NAME  导入目标名；缺省 Engine::Engine
#
# 说明
#   该 Config 与配置无关（INTERFACE 目标），单配置 / 多配置生成器共用一份。
# =============================================================================

if(NOT PKG_DIR OR NOT DEPS)
    message(FATAL_ERROR "生成聚合包配置：缺少参数 PKG_DIR / DEPS")
endif()

if(NOT TARGET_NAME)
    set(TARGET_NAME "Engine::Engine")
endif()

file(TO_CMAKE_PATH "${PKG_DIR}" PKG_DIR)
file(MAKE_DIRECTORY "${PKG_DIR}")

set(DEP_FIND "")
set(DEP_TARGETS "")
foreach(_dep IN LISTS DEPS)
    string(APPEND DEP_FIND "find_dependency(${_dep} CONFIG)\n")
    list(APPEND DEP_TARGETS "${_dep}::${_dep}")
endforeach()

set(_template [=[# =============================================================================
# Engine 聚合层包配置（构建期生成物，勿手改）
# 由 Engine/cmake/生成聚合包配置.cmake 生成
# =============================================================================

if(TARGET @TARGET_NAME@)
    return()
endif()

include(CMakeFindDependencyMacro)
@DEP_FIND@
add_library(@TARGET_NAME@ INTERFACE IMPORTED)
set_target_properties(@TARGET_NAME@ PROPERTIES
    INTERFACE_LINK_LIBRARIES "@DEP_TARGETS@"
)
]=])

string(CONFIGURE "${_template}" _config_text @ONLY)
file(WRITE "${PKG_DIR}/EngineConfig.cmake" "${_config_text}")

message(STATUS "聚合包配置已生成：${PKG_DIR}/EngineConfig.cmake")
