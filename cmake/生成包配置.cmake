# =============================================================================
# 生成引擎层包配置（find_package 原型，cmake -P 运行）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineFoundation/cmake/生成包配置.cmake
#
# 参数
#   LAYER / PKG_DIR / LIB_NAME / DEPS / INCLUDE_EXTRA / LINK_LIBS / SYS_LIBS
#   SHADER_REL / ANCHOR_REL / TARGET_NAME
#   LAYOUT   single（默认）| multi
#   CONFIG   single 布局的构建配置（Debug / Release）
#   CONFIGS  multi 布局的配置列表（默认 Debug;Release）
#
# 两种布局
#   single：<包根>/lib/<库>.lib、<包根>/include、<包根>/include/<锚点>
#   multi ：<包根>/lib/<配置>/<库>.lib、<包根>/include/<配置>、按 $<CONFIG> 选择
#
# 说明
#   路径全部相对包根（Config 所在目录上溯三级），构建树与版本缓存条目共用同一写法。
#   multi 布局的 RelWithDebInfo / MinSizeRel 映射到 Release 的库与锚点。
# =============================================================================

if(NOT LAYER OR NOT PKG_DIR)
    message(FATAL_ERROR "生成包配置：缺少参数 LAYER / PKG_DIR")
endif()

if(NOT LAYOUT)
    set(LAYOUT "single")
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
if(NOT CONFIGS)
    set(CONFIGS "Debug;Release")
endif()
if("${LAYOUT}" STREQUAL "single" AND NOT CONFIG)
    message(FATAL_ERROR "生成包配置：single 布局缺少 CONFIG")
endif()

file(TO_CMAKE_PATH "${PKG_DIR}" PKG_DIR)
file(MAKE_DIRECTORY "${PKG_DIR}")

# 依赖与链接项
set(DEP_FIND "")
set(DEP_TARGETS "")
foreach(_dep IN LISTS DEPS)
    string(APPEND DEP_FIND "find_dependency(${_dep} CONFIG)\n")
    list(APPEND DEP_TARGETS "${_dep}::${_dep}")
endforeach()

# 第三方依赖包：CONFIG 模式（如 nlohmann_json）与 MODULE 模式（如 Vulkan）
set(PKG_FIND "")
foreach(_pkg IN LISTS PKG_DEPS_CONFIG)
    set(_ver "${PKG_DEPS_VERSION_${_pkg}}")
    if(NOT "${_ver}" STREQUAL "")
        string(APPEND PKG_FIND "find_dependency(${_pkg} ${_ver} CONFIG)\n")
    else()
        string(APPEND PKG_FIND "find_dependency(${_pkg} CONFIG)\n")
    endif()
    list(APPEND DEP_TARGETS "${_pkg}::${_pkg}")
endforeach()
foreach(_pkg IN LISTS PKG_DEPS_MODULE)
    set(_ver "${PKG_DEPS_VERSION_${_pkg}}")
    if(NOT "${_ver}" STREQUAL "")
        string(APPEND PKG_FIND "find_dependency(${_pkg} ${_ver})\n")
    else()
        string(APPEND PKG_FIND "find_dependency(${_pkg})\n")
    endif()
    list(APPEND DEP_TARGETS "${_pkg}::${_pkg}")
endforeach()

set(LINK_TARGETS "${DEP_TARGETS}")
foreach(_item IN LISTS LINK_LIBS SYS_LIBS)
    list(APPEND LINK_TARGETS "${_item}")
endforeach()
# 层内私有第三方静态库（随包发布到 <包根>/lib/）
foreach(_lib IN LISTS PRIVATE_LIBS)
    list(APPEND LINK_TARGETS "\${_byjy_pkg_root}/lib/${_lib}")
endforeach()

set(_text "# =============================================================================
# ${LAYER} 包配置（构建期生成物，勿手改）
# 由 Engine/EngineFoundation/cmake/生成包配置.cmake 生成
# =============================================================================

if(TARGET ${TARGET_NAME})
    return()
endif()

include(CMakeFindDependencyMacro)
${DEP_FIND}${PKG_FIND}
# 包根：<包根>/lib/cmake/${LAYER} → 上溯三级
get_filename_component(_byjy_pkg_root \"\${CMAKE_CURRENT_LIST_DIR}/../../..\" ABSOLUTE)

add_library(${TARGET_NAME} STATIC IMPORTED)
")

if("${LAYOUT}" STREQUAL "single")
    string(TOUPPER "${CONFIG}" CONFIG_UPPER)
    string(APPEND _text "set_target_properties(${TARGET_NAME} PROPERTIES
    IMPORTED_CONFIGURATIONS \"${CONFIG_UPPER}\"
    IMPORTED_LOCATION \"\${_byjy_pkg_root}/lib/${LIB_NAME}.lib\"
    IMPORTED_LOCATION_${CONFIG_UPPER} \"\${_byjy_pkg_root}/lib/${LIB_NAME}.lib\"
    INTERFACE_INCLUDE_DIRECTORIES \"\${_byjy_pkg_root}/include;${INCLUDE_EXTRA}\"
    INTERFACE_LINK_LIBRARIES \"${LINK_TARGETS}\"
)

set(_byjy_anchor \"\${_byjy_pkg_root}/include/${ANCHOR_REL}\")
if(EXISTS \"\${_byjy_anchor}\")
    if(MSVC)
        set_property(TARGET ${TARGET_NAME} APPEND PROPERTY
            INTERFACE_COMPILE_OPTIONS \"/FI\${_byjy_anchor}\")
    else()
        set_property(TARGET ${TARGET_NAME} APPEND PROPERTY
            INTERFACE_COMPILE_OPTIONS \"-include\" \"\${_byjy_anchor}\")
    endif()
else()
    message(WARNING \"${LAYER} 包配置：缺少版次锚点头 \${_byjy_anchor}\")
endif()
")
else()
    # multi：按配置给库位置、包含根与锚点
    set(_upper_cfgs "")
    foreach(_cfg IN LISTS CONFIGS)
        string(TOUPPER "${_cfg}" _u)
        list(APPEND _upper_cfgs "${_u}")
    endforeach()
    list(REMOVE_DUPLICATES _upper_cfgs)
    list(JOIN _upper_cfgs ";" _upper_str)

    string(APPEND _text "set_target_properties(${TARGET_NAME} PROPERTIES
    IMPORTED_CONFIGURATIONS \"${_upper_str}\"
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release
    MAP_IMPORTED_CONFIG_MINSIZEREL Release
")
    foreach(_cfg IN LISTS CONFIGS)
        string(TOUPPER "${_cfg}" _u)
        string(APPEND _text "    IMPORTED_LOCATION_${_u} \"\${_byjy_pkg_root}/lib/${_cfg}/${LIB_NAME}.lib\"\n")
    endforeach()

    # 包含根：按 $<CONFIG> 选对应快照；额外配置复用 Release
    set(_inc_exprs "")
    foreach(_cfg IN LISTS CONFIGS)
        list(APPEND _inc_exprs "$<$<CONFIG:${_cfg}>:\${_byjy_pkg_root}/include/${_cfg}>")
    endforeach()
    if("Release" IN_LIST CONFIGS)
        list(APPEND _inc_exprs
            "$<$<CONFIG:RelWithDebInfo>:\${_byjy_pkg_root}/include/Release>"
            "$<$<CONFIG:MinSizeRel>:\${_byjy_pkg_root}/include/Release>")
    endif()
    list(JOIN _inc_exprs ";" _inc_str)
    if(NOT "${INCLUDE_EXTRA}" STREQUAL "")
        set(_inc_str "${_inc_str};${INCLUDE_EXTRA}")
    endif()
    string(APPEND _text "    INTERFACE_INCLUDE_DIRECTORIES \"${_inc_str}\"\n")
    string(APPEND _text "    INTERFACE_LINK_LIBRARIES \"${LINK_TARGETS}\"\n)\n\n")

    # 锚点：MSVC 用 /FI 生成器表达式；其他编译器用 -include + 路径两条
    string(APPEND _text "if(MSVC)\n")
    foreach(_cfg IN LISTS CONFIGS)
        string(APPEND _text "    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY INTERFACE_COMPILE_OPTIONS\n")
        string(APPEND _text "        \"$<$<CONFIG:${_cfg}>:/FI\${_byjy_pkg_root}/include/${_cfg}/${ANCHOR_REL}>\")\n")
    endforeach()
    if("Release" IN_LIST CONFIGS)
        string(APPEND _text "    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY INTERFACE_COMPILE_OPTIONS\n")
        string(APPEND _text "        \"$<$<OR:$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:/FI\${_byjy_pkg_root}/include/Release/${ANCHOR_REL}>\")\n")
    endif()
    string(APPEND _text "else()\n")
    foreach(_cfg IN LISTS CONFIGS)
        string(APPEND _text "    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY INTERFACE_COMPILE_OPTIONS\n")
        string(APPEND _text "        \"$<$<CONFIG:${_cfg}>:-include>\"\n")
        string(APPEND _text "        \"$<$<CONFIG:${_cfg}>:\${_byjy_pkg_root}/include/${_cfg}/${ANCHOR_REL}>\")\n")
    endforeach()
    string(APPEND _text "endif()\n")
endif()

# ---- 导出版本 + 依赖版本校验（配置期，等价于 byjy_banben_hedui） ----
set(_version_code "")
if(NOT "${TOKEN}" STREQUAL "")
    string(APPEND _version_code "\n# ---- 导出版本（供上层做一致性校验） ----\n")
    string(APPEND _version_code "set(${LAYER}_VERSION \"\")\n")
    string(APPEND _version_code "set(${LAYER}_VERSION_DEBUG \"\")\n")
    string(APPEND _version_code "set(${LAYER}_VERSION_RELEASE \"\")\n")
    if("${LAYOUT}" STREQUAL "single")
        string(TOUPPER "${CONFIG}" _vu)
        string(APPEND _version_code "set(_byjy_ver_anchor \"\${_byjy_pkg_root}/include/${ANCHOR_REL}\")\n")
        string(APPEND _version_code "if(EXISTS \"\${_byjy_ver_anchor}\")\n")
        string(APPEND _version_code "    file(STRINGS \"\${_byjy_ver_anchor}\" _byjy_ver_lines REGEX \"byjy_stamp_${TOKEN}_\")\n")
        string(APPEND _version_code "    foreach(_byjy_ver_line IN LISTS _byjy_ver_lines)\n")
        string(APPEND _version_code "        if(_byjy_ver_line MATCHES \"byjy_stamp_${TOKEN}_([0-9a-f]+)\")\n")
        string(APPEND _version_code "            set(${LAYER}_VERSION_${_vu} \"\${CMAKE_MATCH_1}\")\n")
        string(APPEND _version_code "            set(${LAYER}_VERSION \"\${CMAKE_MATCH_1}\")\n")
        string(APPEND _version_code "            break()\n")
        string(APPEND _version_code "        endif()\n")
        string(APPEND _version_code "    endforeach()\n")
        string(APPEND _version_code "endif()\n")
    else()
        foreach(_cfg IN LISTS CONFIGS)
            string(TOUPPER "${_cfg}" _vu)
            string(APPEND _version_code "set(_byjy_ver_anchor \"\${_byjy_pkg_root}/include/${_cfg}/${ANCHOR_REL}\")\n")
            string(APPEND _version_code "if(EXISTS \"\${_byjy_ver_anchor}\")\n")
            string(APPEND _version_code "    file(STRINGS \"\${_byjy_ver_anchor}\" _byjy_ver_lines REGEX \"byjy_stamp_${TOKEN}_\")\n")
            string(APPEND _version_code "    foreach(_byjy_ver_line IN LISTS _byjy_ver_lines)\n")
            string(APPEND _version_code "        if(_byjy_ver_line MATCHES \"byjy_stamp_${TOKEN}_([0-9a-f]+)\")\n")
            string(APPEND _version_code "            set(${LAYER}_VERSION_${_vu} \"\${CMAKE_MATCH_1}\")\n")
            string(APPEND _version_code "            break()\n")
            string(APPEND _version_code "        endif()\n")
            string(APPEND _version_code "    endforeach()\n")
            string(APPEND _version_code "endif()\n")
        endforeach()
    endif()
endif()

set(_dep_check "")
foreach(_dep IN LISTS DEPS)
    foreach(_cfg IN ITEMS Debug Release)
        string(TOUPPER "${_cfg}" _du)
        set(_recorded "${DEP_VERSION_${_dep}_${_cfg}}")
        string(APPEND _dep_check "if(DEFINED ${_dep}_VERSION_${_du} AND NOT \"\${${_dep}_VERSION_${_du}}\" STREQUAL \"\" AND NOT \"${_recorded}\" STREQUAL \"\" AND NOT \"\${${_dep}_VERSION_${_du}}\" STREQUAL \"${_recorded}\")\n")
        string(APPEND _dep_check "    message(FATAL_ERROR \"${LAYER}：依赖版本错配（${_cfg}）\\n"
            "  ${_dep} 构建时使用的是 ${_recorded}\\n"
            "  本次解析到的是 \${${_dep}_VERSION_${_du}}\\n"
            "  头与库不同版次会导致锚点符号在链接期找不到（LNK2019）。\")\n")
        string(APPEND _dep_check "endif()\n")
    endforeach()
endforeach()

string(APPEND _text "${_version_code}${_dep_check}")

# 可选：本层运行期资源目录
if(NOT "${SHADER_REL}" STREQUAL "")
    string(APPEND _text "\nset(${LAYER}_SHADER_DIR \"\${_byjy_pkg_root}/${SHADER_REL}\")\n")
endif()

file(WRITE "${PKG_DIR}/${LAYER}Config.cmake" "${_text}")
message(STATUS "包配置已生成：${PKG_DIR}/${LAYER}Config.cmake（${LAYOUT}）")
