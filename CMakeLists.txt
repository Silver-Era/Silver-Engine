# =============================================================================
# EngineFoundation · 测试工程
# -----------------------------------------------------------------------------
# 定位：本层用例随本层源码一起存放、一起演进。直接编译本层源码头，链接本层
#       已构建的静态库；不再经过测试层的版本锁、头快照与整体归档。
# 产物：tests/EngineFoundationTests.exe
# 用法：
#     cmake --preset x64-Debug
#     cmake --build --preset build-Debug
# 前置：先构成本层静态库（out/build/x64-<配置>/lib/EngineFoundation.lib）
# =============================================================================
cmake_minimum_required(VERSION 3.24)

if(MSVC)
    add_compile_options(/WX-)
endif()

project(EngineFoundationTests LANGUAGES C CXX)

# 导出编译数据库（供 IDE / 语言工具链读取本工程的包含路径与宏；Ninja 生成器默认不产出该文件）
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(TESTS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" ABSOLUTE)
get_filename_component(LAYER_ROOT "${TESTS_ROOT}/.." ABSOLUTE)
get_filename_component(PROJECT_ROOT "${LAYER_ROOT}/../.." ABSOLUTE)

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
# 按构建类型选本层静态库，再由共享函数导入（不走版本锁 / 头快照 / 版次锚点）
# -----------------------------------------------------------------------------
if("${CMAKE_BUILD_TYPE}" STREQUAL "Release"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "RelWithDebInfo"
   OR "${CMAKE_BUILD_TYPE}" STREQUAL "MinSizeRel")
    set(TESTS_LIB_CONFIG "Release")
else()
    set(TESTS_LIB_CONFIG "Debug")
endif()
set(TESTS_LAYER_LIB "${LAYER_ROOT}/out/build/x64-${TESTS_LIB_CONFIG}/lib/EngineFoundation.lib")
if(NOT EXISTS "${TESTS_LAYER_LIB}")
    message(FATAL_ERROR
        "未找到本层静态库：${TESTS_LAYER_LIB}\n"
        "  请先构成本层：cmake --preset x64-${TESTS_LIB_CONFIG} && cmake --build --preset build-${TESTS_LIB_CONFIG}")
endif()

include("${PROJECT_ROOT}/Engine/EngineFoundation/cmake/接入下层.cmake")
byjy_jieru_yigoujian(EngineFoundation "${LAYER_ROOT}"
    "BYJY_ENGINE_FOUNDATION" "${TESTS_LAYER_LIB}")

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

add_executable(EngineFoundationTests
    "${TESTS_ROOT}/entry/薄入口.cpp"
    ${TESTS_SOURCES}
)

target_include_directories(EngineFoundationTests PRIVATE
    "${PROJECT_ROOT}"
    "${TESTS_ROOT}"
    ${BYJY_ENGINE_FOUNDATION_OUT_INC}
    # Draco 测试夹具（仅在测试内用编码器生成压缩 GLB；引擎侧只使用解码器）
    "${LAYER_ROOT}/external/draco"
    "${LAYER_ROOT}/external/draco/src"
)
target_link_libraries(EngineFoundationTests PRIVATE EngineFoundation GTest::gtest)

if(MSVC)
    target_compile_options(EngineFoundationTests PRIVATE /utf-8 /MP)
    target_compile_definitions(EngineFoundationTests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

set_target_properties(EngineFoundationTests PROPERTIES
    OUTPUT_NAME "EngineFoundationTests"
    RUNTIME_OUTPUT_DIRECTORY "${TESTS_ROOT}/$<0:>"
)
