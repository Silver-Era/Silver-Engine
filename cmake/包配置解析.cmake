# =============================================================================
# 包配置解析 —— 版本锁 → <层>_DIR（find_package 原型）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineFoundation/cmake/包配置解析.cmake
#
# 用法
#   include("<Engine>/EngineFoundation/cmake/包配置解析.cmake")
#   byjy_baogao_jiexi(EngineFoundation "<Engine>/EngineFoundation" Debug)
#   find_package(EngineFoundation CONFIG REQUIRED)
#
# 解析口径
#   锁空   → <层>/out/build/x64-<配置>/lib/cmake/<层>
#   锁非空 → 版本缓存/<层>/x64-<配置>/<哈希>/lib/cmake/<层>
# 缺失硬失败，不静默回退；输出 <层>_DIR 缓存变量，供 find_package 直接命中。
#
# 说明
#   <层>_DIR 用 FORCE 写缓存：锁值变更后重新配置即可生效，不会残留旧路径。
#
# 限制
#   仅单配置（Ninja 双树）；多配置生成器需按配置分目录，留待后续。
# =============================================================================

include_guard(GLOBAL)

include("${CMAKE_CURRENT_LIST_DIR}/版本工具.cmake")

# -----------------------------------------------------------------------------
# 版本锁 → 包配置目录
#   byjy_baogao_jiexi(<层名> <层目录> <Debug|Release>)
#
# 输出
#   <层名>_DIR  该配置的包目录（含 <层名>Config.cmake）
# -----------------------------------------------------------------------------
function(byjy_baogao_jiexi _layer _layer_dir _cfg)
    # 聚合层无版本锁 / 无版本缓存：直接取构建树里的包
    if("${_layer}" STREQUAL "Engine")
        set(_pkg "${_layer_dir}/out/build/x64-${_cfg}/lib/cmake/SilverEngine")
        if(NOT EXISTS "${_pkg}/SilverEngineConfig.cmake")
            message(FATAL_ERROR
                "包配置解析：找不到 SilverEngine 聚合层的 ${_cfg} 包\n"
                "  期望位置：${_pkg}/SilverEngineConfig.cmake\n"
                "  处理方式：先配置 Engine 聚合层的 x64-${_cfg} 构建树（包配置在配置期生成）。")
        endif()
        set("SilverEngine_DIR" "${_pkg}" CACHE PATH "SilverEngine 包配置目录（聚合层构建树）" FORCE)
        message(STATUS "包配置：SilverEngine / ${_cfg} → 聚合层构建树（${_pkg}）")
        return()
    endif()

    if(EXISTS "${BYJY_BANBEN_LOCK_FILE}")
        include("${BYJY_BANBEN_LOCK_FILE}")
    endif()

    set(_lock "${BYJY_LOCK_${_layer}_${_cfg}}")

    # 缓存条目按配置分开，而多配置生成器在配置期只有一个 find_package；
    # 当前无法用单个 <层>_DIR 同时表达两个配置，故锁非空 + 多配置直接硬失败。
    if(CMAKE_CONFIGURATION_TYPES AND NOT "${_lock}" STREQUAL "")
        message(FATAL_ERROR
            "包配置解析：多配置生成器 + 版本锁尚未支持（${_layer} / ${_cfg} 锁定 ${_lock}）\n"
            "  版本缓存条目按配置分开，单个 <层>_DIR 无法同时表达 Debug / Release。\n"
            "  处理方式：① 清空 Engine/版本锁.cmake 对应条目（跟随构建树）；\n"
            "            ② 或改用单配置生成器（Ninja 双树）锁定版本。")
    endif()

    if("${_lock}" STREQUAL "")
        set(_root "${_layer_dir}/out/build/x64-${_cfg}")
        set(_source "跟随最新构建树")
    else()
        set(_root "${BYJY_BANBEN_CACHE_ROOT}/${_layer}/x64-${_cfg}/${_lock}")
        set(_source "锁定 ${_lock}")
    endif()

    set(_pkg "${_root}/lib/cmake/${_layer}")
    if(NOT EXISTS "${_pkg}/${_layer}Config.cmake")
        message(FATAL_ERROR
            "包配置解析：找不到 ${_layer} 的 ${_cfg} 包（${_source}）\n"
            "  期望位置：${_pkg}/${_layer}Config.cmake\n"
            "  处理方式：\n"
            "    ① 构建 ${_layer} 的 x64-${_cfg} 树（包配置随构建产出）；\n"
            "    ② 若使用版本缓存，确认该版本已发布且包含 lib/cmake。")
    endif()

    set("${_layer}_DIR" "${_pkg}" CACHE PATH "${_layer} 包配置目录（由版本锁解析）" FORCE)

    # Foundation 的公共 ABI 依赖 nlohmann_json（Event 内嵌 json）：
    # 包配置会 find_dependency(nlohmann_json)，这里把包目录指向随源码附带的 Json 包，
    # 消费者无需再手工指定 nlohmann_json_DIR。
    if("${_layer}" STREQUAL "EngineFoundation")
        set(_json_dir "${_layer_dir}/external/Json")
        if(EXISTS "${_json_dir}/nlohmann_jsonConfig.cmake")
            set(nlohmann_json_DIR "${_json_dir}" CACHE PATH "nlohmann_json 包配置目录（随 Foundation 源码）" FORCE)
        endif()
    endif()

    message(STATUS "包配置：${_layer} / ${_cfg} → ${_source}（${_pkg}）")
endfunction()
