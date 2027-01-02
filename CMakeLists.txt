# =============================================================================
# EngineSystem · 测试工程
# -----------------------------------------------------------------------------
# 定位：本层用例随本层源码一起存放、一起演进。直接编译本层源码头，链接本层
#       与 EngineFoundation 已构建的静态库；不经过测试层的版本锁与头快照。
# 产物：tests/EngineSystemTests.exe
# 用法：
#     cmake --preset x64-Debug
#     cmake --build --preset build-Debug
# 前置：先按顺序构建 EngineFoundation → EngineSystem 静态库
# =============================================================================
cmake_minimum_required(VERSION 3.24)

if(MSVC)
    add_compile_options(/WX-)
endif()

project(EngineSystemTests LANGUAGES C CXX)

# 导出编译数据库（供 IDE / 语言工具链读取本工程的包含路径与宏；Ninja 生成器默认不产出该文件）
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(TESTS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" ABSOLUTE)
get_filename_component(LAYER_ROOT "${TESTS_ROOT}/.." ABSOLUTE)
get_filename_component(PROJECT_ROOT "${LAYER_ROOT}/../.." ABSOLUTE)
get_filename_component(FOUNDATION_ROOT "${PROJECT_ROOT}/Engine/EngineFoundation" ABSOLUTE)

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
# 按构建类型选静态库，再由共享函数导入（不走版本锁 / 头快照 / 版次锚点）
# -----------------------------------------------------------------------------
if("${CMAKE_BUILD_TYPE}" STREQUAL "Release"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "RelWithDebInfo"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "MinSizeRel")
    set(TESTS_LIB_CONFIG "Release")
else()
    set(TESTS_LIB_CONFIG "Debug")
endif()
set(TESTS_FOUNDATION_LIB "${FOUNDATION_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineFoundation.lib")
set(TESTS_LAYER_LIB "${LAYER_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineSystem.lib")
if(NOT EXISTS "${TESTS_FOUNDATION_LIB}" OR NOT EXISTS "${TESTS_LAYER_LIB}")
    message(FATAL_ERROR
        "未找到依赖静态库：\n  ${TESTS_FOUNDATION_LIB}\n  ${TESTS_LAYER_LIB}\n"
        "  请先构建 EngineFoundation 与 EngineSystem 的 x64-${TESTS_LIB_CONFIG} 树")
endif()

include("${PROJECT_ROOT}/Engine/EngineFoundation/cmake/接入下层.cmake")
byjy_jieru_yigoujian(EngineFoundation "${FOUNDATION_ROOT}"
    "BYJY_ENGINE_FOUNDATION" "${TESTS_FOUNDATION_LIB}")
byjy_jieru_yigoujian(EngineSystem "${LAYER_ROOT}"
    "BYJY_ENGINE_SYSTEM" "${TESTS_LAYER_LIB}" EngineFoundation)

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

add_executable(EngineSystemTests
    "${TESTS_ROOT}/entry/薄入口.cpp"
    ${TESTS_SOURCES}
)

target_include_directories(EngineSystemTests PRIVATE
    "${PROJECT_ROOT}"
    "${TESTS_ROOT}"
    ${BYJY_ENGINE_SYSTEM_OUT_INC}
    # 层内测试会直接 include backend/内部头，bullet3 是本层私有依赖，此处显式补根
    "${LAYER_ROOT}/external/bullet3/src"
    # 采集器公共扩展头含 SDL3 类型（本层私有实现依赖；测试直接喂入 SDL 事件）
    "${LAYER_ROOT}/external/SDL3/include"
    "${LAYER_ROOT}/external/SDL3/include/build_config"
)
target_link_libraries(EngineSystemTests PRIVATE EngineSystem GTest::gtest)

if(MSVC)
    target_compile_options(EngineSystemTests PRIVATE /utf-8 /MP)
    target_compile_definitions(EngineSystemTests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

set_target_properties(EngineSystemTests PROPERTIES
    OUTPUT_NAME "EngineSystemTests"
    RUNTIME_OUTPUT_DIRECTORY "${TESTS_ROOT}/$<0:>"
)
