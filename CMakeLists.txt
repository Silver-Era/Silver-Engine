# =============================================================================
# EngineRenderer · 测试工程
# -----------------------------------------------------------------------------
# 定位：本层用例随本层源码一起存放、一起演进。直接编译本层源码头，链接本层
#       与 EngineSystem / EngineFoundation 已构建的静态库。
# 产物：tests/EngineRendererTests.exe
# 资源：着色器在配置期从本层构建树拷到本工程根，与所链静态库同版次；
#       渲染用例按「可执行文件目录 / shaders」解析，故产物必须落在本工程根。
# 用法：
#     cmake --preset x64-Debug
#     cmake --build --preset build-Debug
# 前置：先按顺序构建 Foundation → System → Renderer 静态库
# =============================================================================
cmake_minimum_required(VERSION 3.24)

if(MSVC)
    add_compile_options(/WX-)
endif()

project(EngineRendererTests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(TESTS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" ABSOLUTE)
get_filename_component(LAYER_ROOT "${TESTS_ROOT}/.." ABSOLUTE)
get_filename_component(PROJECT_ROOT "${LAYER_ROOT}/../.." ABSOLUTE)
get_filename_component(FOUNDATION_ROOT "${PROJECT_ROOT}/Engine/EngineFoundation" ABSOLUTE)
get_filename_component(SYSTEM_ROOT "${PROJECT_ROOT}/Engine/EngineSystem" ABSOLUTE)

# -----------------------------------------------------------------------------
# 链接响应文件 BOM 包装（中文对象名，Ninja 专用）
# -----------------------------------------------------------------------------
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.21)
    set(_wrapper "${LAYER_ROOT}/cmake/link_rsp_bom.ps1")
    find_program(_powershell NAMES powershell powershell.exe)
    if(EXISTS "${_wrapper}" AND _powershell)
        set(CMAKE_CXX_LINKER_LAUNCHER
            "${_powershell};-NoProfile;-ExecutionPolicy;Bypass;-File;${_wrapper}")
    else()
        message(WARNING "未找到链接包装器或 PowerShell，中文对象名的链接可能报 LNK1104")
    endif()
endif()

# -----------------------------------------------------------------------------
# 本层对外面（已并入 EngineSystem / EngineFoundation 对外面，并携带 Vulkan / SDL3 面）
# -----------------------------------------------------------------------------
include("${LAYER_ROOT}/cmake/对外接口.cmake")

# 按构建类型选静态库
if("${CMAKE_BUILD_TYPE}" STREQUAL "Release"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "RelWithDebInfo"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "MinSizeRel")
    set(TESTS_LIB_CONFIG "Release")
else()
    set(TESTS_LIB_CONFIG "Debug")
endif()
set(TESTS_FOUNDATION_LIB "${FOUNDATION_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineFoundation.lib")
set(TESTS_SYSTEM_LIB "${SYSTEM_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineSystem.lib")
set(TESTS_LAYER_LIB "${LAYER_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineRenderer.lib")
if(NOT EXISTS "${TESTS_FOUNDATION_LIB}" OR NOT EXISTS "${TESTS_SYSTEM_LIB}" OR NOT EXISTS "${TESTS_LAYER_LIB}")
    message(FATAL_ERROR
        "未找到依赖静态库：\n  ${TESTS_FOUNDATION_LIB}\n  ${TESTS_SYSTEM_LIB}\n  ${TESTS_LAYER_LIB}\n"
        "  请先构建 Foundation → System → Renderer 的 x64-${TESTS_LIB_CONFIG} 树")
endif()

# -----------------------------------------------------------------------------
# 三个静态库（导入）
# -----------------------------------------------------------------------------
add_library(EngineFoundation STATIC IMPORTED)
set_target_properties(EngineFoundation PROPERTIES IMPORTED_LOCATION "${TESTS_FOUNDATION_LIB}")
target_include_directories(EngineFoundation INTERFACE ${BYJY_ENGINE_FOUNDATION_OUT_INC})
if(NOT "${BYJY_ENGINE_FOUNDATION_OUT_DEF}" STREQUAL "")
    target_compile_definitions(EngineFoundation INTERFACE ${BYJY_ENGINE_FOUNDATION_OUT_DEF})
endif()
if(NOT "${BYJY_ENGINE_FOUNDATION_OUT_LINK}" STREQUAL "")
    target_link_libraries(EngineFoundation INTERFACE ${BYJY_ENGINE_FOUNDATION_OUT_LINK})
endif()
if(NOT "${BYJY_ENGINE_FOUNDATION_OUT_SYS}" STREQUAL "")
    target_link_libraries(EngineFoundation INTERFACE ${BYJY_ENGINE_FOUNDATION_OUT_SYS})
endif()

add_library(EngineSystem STATIC IMPORTED)
set_target_properties(EngineSystem PROPERTIES IMPORTED_LOCATION "${TESTS_SYSTEM_LIB}")
target_include_directories(EngineSystem INTERFACE ${BYJY_ENGINE_SYSTEM_OUT_INC})
target_link_libraries(EngineSystem INTERFACE EngineFoundation)
if(NOT "${BYJY_ENGINE_SYSTEM_OUT_DEF}" STREQUAL "")
    target_compile_definitions(EngineSystem INTERFACE ${BYJY_ENGINE_SYSTEM_OUT_DEF})
endif()
if(NOT "${BYJY_ENGINE_SYSTEM_OUT_LINK}" STREQUAL "")
    target_link_libraries(EngineSystem INTERFACE ${BYJY_ENGINE_SYSTEM_OUT_LINK})
endif()
if(NOT "${BYJY_ENGINE_SYSTEM_OUT_SYS}" STREQUAL "")
    target_link_libraries(EngineSystem INTERFACE ${BYJY_ENGINE_SYSTEM_OUT_SYS})
endif()

add_library(EngineRenderer STATIC IMPORTED)
set_target_properties(EngineRenderer PROPERTIES IMPORTED_LOCATION "${TESTS_LAYER_LIB}")
target_include_directories(EngineRenderer INTERFACE ${BYJY_RENDERER_OUT_INC})
target_link_libraries(EngineRenderer INTERFACE EngineSystem)
if(NOT "${BYJY_RENDERER_OUT_DEF}" STREQUAL "")
    target_compile_definitions(EngineRenderer INTERFACE ${BYJY_RENDERER_OUT_DEF})
endif()
if(NOT "${BYJY_RENDERER_OUT_LINK}" STREQUAL "")
    target_link_libraries(EngineRenderer INTERFACE ${BYJY_RENDERER_OUT_LINK})
endif()
if(NOT "${BYJY_RENDERER_OUT_SYS}" STREQUAL "")
    target_link_libraries(EngineRenderer INTERFACE ${BYJY_RENDERER_OUT_SYS})
endif()

# -----------------------------------------------------------------------------
# 着色器：从本层构建树拷到本工程根（与所链 EngineRenderer.lib 同版次）
# -----------------------------------------------------------------------------
set(TESTS_RENDERER_TREE "${LAYER_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}")
if(IS_DIRECTORY "${TESTS_RENDERER_TREE}/shaders")
    file(COPY "${TESTS_RENDERER_TREE}/shaders" DESTINATION "${TESTS_ROOT}")
    message(STATUS "着色器已拷贝：${TESTS_RENDERER_TREE}/shaders → ${TESTS_ROOT}/shaders")
else()
    message(WARNING "未找到着色器目录：${TESTS_RENDERER_TREE}/shaders（渲染用例需要它，请先构建本层）")
endif()

# -----------------------------------------------------------------------------
# googletest（本层测试专用副本）
# -----------------------------------------------------------------------------
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
add_subdirectory("${TESTS_ROOT}/third_party/googletest"
    "${CMAKE_BINARY_DIR}/googletest" EXCLUDE_FROM_ALL)

# -----------------------------------------------------------------------------
# 测试可执行文件
# -----------------------------------------------------------------------------
file(GLOB_RECURSE TESTS_SOURCES CONFIGURE_DEPENDS "${TESTS_ROOT}/src/*.cpp")

add_executable(EngineRendererTests
    "${TESTS_ROOT}/entry/薄入口.cpp"
    ${TESTS_SOURCES}
)

target_include_directories(EngineRendererTests PRIVATE
    "${PROJECT_ROOT}"
    "${TESTS_ROOT}"
    ${BYJY_RENDERER_OUT_INC}
)
target_link_libraries(EngineRendererTests PRIVATE EngineRenderer GTest::gtest)

if(MSVC)
    target_compile_options(EngineRendererTests PRIVATE /utf-8 /MP)
    target_compile_definitions(EngineRendererTests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

set_target_properties(EngineRendererTests PROPERTIES
    OUTPUT_NAME "EngineRendererTests"
    RUNTIME_OUTPUT_DIRECTORY "${TESTS_ROOT}"
)
