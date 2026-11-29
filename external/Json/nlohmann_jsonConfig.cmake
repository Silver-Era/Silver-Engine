# =============================================================================
# nlohmann_json 包配置（随源码副本提供，header-only）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineFoundation/external/Json/nlohmann_jsonConfig.cmake
# 用法：-Dnlohmann_json_DIR=<本目录> 或把本目录加入 CMAKE_PREFIX_PATH
# 目标：nlohmann_json::nlohmann_json（INTERFACE，仅提供包含根）
# =============================================================================

if(TARGET nlohmann_json::nlohmann_json)
    return()
endif()

get_filename_component(_byjy_json_root "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)

add_library(nlohmann_json::nlohmann_json INTERFACE IMPORTED)
set_target_properties(nlohmann_json::nlohmann_json PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${_byjy_json_root}"
)
