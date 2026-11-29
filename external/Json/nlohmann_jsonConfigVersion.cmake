# =============================================================================
# nlohmann_json 包版本文件
# 版本与 external/Json/nlohmann/json.hpp 内的 NLOHMANN_JSON_VERSION_* 保持一致。
# =============================================================================

set(PACKAGE_VERSION "3.12.0")

if(PACKAGE_FIND_VERSION)
    if(PACKAGE_FIND_VERSION VERSION_EQUAL PACKAGE_VERSION)
        set(PACKAGE_VERSION_EXACT TRUE)
        set(PACKAGE_VERSION_COMPATIBLE TRUE)
    elseif(PACKAGE_FIND_VERSION VERSION_LESS PACKAGE_VERSION)
        set(PACKAGE_VERSION_COMPATIBLE TRUE)
    else()
        set(PACKAGE_VERSION_COMPATIBLE FALSE)
    endif()
else()
    set(PACKAGE_VERSION_COMPATIBLE TRUE)
endif()
