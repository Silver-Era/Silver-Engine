# =============================================================================
# 构建公用 —— 层间接入 / 版本解析 / 测试导入（全项目单一副本）
# -----------------------------------------------------------------------------
# 位置：Engine/EngineFoundation/cmake/接入下层.cmake
#
# 契约
#     各层各自维护 <层>/cmake/对外接口.cmake 声明本层对外面。
#     「本层对外面 = 本层自有面 + 下层对外面」，并入动作由 对外接口.cmake include
#     下层接口文件完成（纯数据赋值，重复 include 无副作用）。
#     本文件是各层共享的构建工具，只保留这一份，不再按层复制。
#
# 提供的函数
#     byjy_jieru_xiaceng()     按「已构建静态库」接入一层（主层构建用）
#     byjy_tou_kuaizhao_gen()  由导入目标反推头快照根
#     byjy_jiexi_jieru()       版本解析 + 导入 + 分配置库位置 + 快照根补齐（主层构建用）
#     byjy_jieru_yigoujian()   直接导入某层构建树里的库（层内测试工程用，不走版本锁/快照）
#
# 函数名为什么是拼音
#     CMake 命令名只能是 ASCII 标识符；写中文会在调用处直接报
#     「Parse error. Expected a command name, got unquoted argument」。
#
# 用法
#     include("${PROJECT_ROOT}/Engine/EngineFoundation/cmake/接入下层.cmake")
#     byjy_jieru_xiaceng(<下层对外接口文件> <对外接口变量前缀> <覆盖库路径变量名>)
#     byjy_jiexi_jieru(<标签> <层名> <层标识> <层目录> <对外接口前缀> <覆盖变量名>)
#     byjy_jieru_yigoujian(<层名> <层目录> <对外接口前缀> <库路径> [额外依赖目标...])
#
# 变量前缀对应的六个对外接口变量
#     <前缀>_OUT_LIB     本层对外传递的静态库名列表（分号分隔）；不产出库时留空
#     <前缀>_OUT_LIBDIR  与 OUT_LIB 一一对应的「该库所在层目录」；可选，
#                        省略或少于库数时，缺少的项按「本层目录」补齐
#     <前缀>_OUT_INC     包含目录
#     <前缀>_OUT_DEF     编译定义
#     <前缀>_OUT_LINK    第三方链接库（文件路径）
#     <前缀>_OUT_SYS     系统库
#
# 库定位顺序（任何情况下都不回退编译下层源码）
#     ① 覆盖变量非空 → 按元素下标与 OUT_LIB 逐项对应，元素个数须与 OUT_LIB 等长；
#        指向的文件不存在 → FATAL_ERROR，不静默降级
#     ② 覆盖变量为空 → 只认 <该库所在层目录>/out/build/x64-<当前配置>/lib/<库名>.lib
#        （多配置生成器配置期无 CMAKE_BUILD_TYPE，默认取 Debug；实际消费的分配置库
#         由调用方用 IMPORTED_LOCATION_<CONFIG> 覆盖）
#        不扫描其它配置的构建树：跨配置混链是 /MD 配 /MDd，且版次锚点必然在链接期失败
#     ③ 仍没有 → FATAL_ERROR，并给出构建产出该库的下层命令
#
# 行为
#     按 OUT_LIB 逐库建立 IMPORTED STATIC 目标（GLOBAL），把本层对外接口里的
#     包含目录 / 编译定义 / 链接库挂到其 INTERFACE 上，供本层向上继续传递。
#     若该库所在构建树的头快照里存在「版本锚点.h」，则把它作为消费 TU 的强制
#     前置包含（MSVC /FI、GCC -include），使头与库不同版次在链接期直接失败。
#     OUT_LIB 为空时只校验接口存在，不建目标。
# =============================================================================

include_guard(GLOBAL)

# 版本解析函数（byjy_banben_*）与接入函数同属构建公用能力，随本文件一并提供
include("${CMAKE_CURRENT_LIST_DIR}/版本工具.cmake")

function(byjy_jieru_xiaceng interface_file prefix override_var)
    if(NOT EXISTS "${interface_file}")
        message(FATAL_ERROR
            "接入下层：找不到下层对外接口文件\n"
            "  期望位置：${interface_file}")
    endif()

    # 读入下层对外面（含其自身已并入的更下层对外面）
    include("${interface_file}")

    set(_name_lib    "${prefix}_OUT_LIB")
    set(_name_libdir "${prefix}_OUT_LIBDIR")
    set(_name_inc    "${prefix}_OUT_INC")
    set(_name_def    "${prefix}_OUT_DEF")
    set(_name_link   "${prefix}_OUT_LINK")
    set(_name_sys    "${prefix}_OUT_SYS")
    # 层内私有第三方静态库（相对已解析库目录，如 EngineBullet3.lib / EngineSDL3.lib）
    set(_name_link_rel "${prefix}_OUT_LINK_REL")

    # OUT_LIBDIR 为可选扩展项，其余五项是契约必需项
    foreach(_name IN ITEMS "${_name_lib}" "${_name_inc}" "${_name_def}" "${_name_link}" "${_name_sys}")
        if(NOT DEFINED ${_name})
            message(FATAL_ERROR
                "接入下层：${interface_file} 未定义变量 ${_name}\n"
                "  契约要求对外接口定义 <变量前缀>_OUT_LIB / _OUT_INC / _OUT_DEF / _OUT_LINK / _OUT_SYS（_OUT_LIBDIR 可选）。")
        endif()
    endforeach()

    set(_lib_names    "${${_name_lib}}")
    set(_include_dirs "${${_name_inc}}")
    set(_compile_defs "${${_name_def}}")
    set(_link_libs    "${${_name_link}}")
    set(_system_libs  "${${_name_sys}}")
    set(_link_rel_libs "")
    if(DEFINED ${_name_link_rel})
        set(_link_rel_libs "${${_name_link_rel}}")
    endif()

    # 下层目录：对外接口固定位于 <下层>/cmake/对外接口.cmake
    get_filename_component(_layer_dir "${interface_file}/../.." ABSOLUTE)
    get_filename_component(_layer_name "${_layer_dir}" NAME)

    if("${_lib_names}" STREQUAL "")
        message(STATUS "接入下层：${_layer_name} 不产出静态库，跳过库定位")
        return()
    endif()

    # ---------- OUT_LIBDIR 逐项补齐（缺省 = 本层目录） ----------
    set(_lib_dirs "")
    if(DEFINED ${_name_libdir})
        set(_lib_dirs "${${_name_libdir}}")
    endif()

    set(_lib_dirs_filled "")
    set(_fill_idx 0)
    foreach(_lib_name IN LISTS _lib_names)
        list(LENGTH _lib_dirs _dir_count)
        if(_fill_idx LESS _dir_count)
            list(GET _lib_dirs ${_fill_idx} _this_dir)
        else()
            set(_this_dir "${_layer_dir}")
        endif()
        list(APPEND _lib_dirs_filled "${_this_dir}")
        math(EXPR _fill_idx "${_fill_idx}+1")
    endforeach()
    set(_lib_dirs "${_lib_dirs_filled}")

    # ---------- 覆盖变量展开（须与 OUT_LIB 等长） ----------
    set(_override_list "${${override_var}}")
    list(LENGTH _lib_names _lib_count)
    list(LENGTH _override_list _override_count)
    if(_override_count GREATER 0 AND NOT _override_count EQUAL _lib_count)
        message(FATAL_ERROR
            "接入下层：${override_var} 的元素个数与 ${prefix}_OUT_LIB 不一致\n"
            "  ${override_var}：${_override_list}（${_override_count} 项）\n"
            "  ${prefix}_OUT_LIB：${_lib_names}（${_lib_count} 项）\n"
            "  该变量一旦非空就不再自动探测；请给出与库数等长的分号列表，或把它置空。")
    endif()

    # ---------- 逐库定位并建立导入目标 ----------
    set(_idx 0)
    foreach(_lib_name IN LISTS _lib_names)
        list(GET _lib_dirs ${_idx} _lib_dir)

        set(_lib_file "")

        # ① 覆盖变量优先
        if(_override_count GREATER 0)
            list(GET _override_list ${_idx} _override_one)
            if(EXISTS "${_override_one}")
                set(_lib_file "${_override_one}")
            else()
                message(FATAL_ERROR
                    "接入下层：${override_var} 第 ${_idx} 项指向的文件不存在\n"
                    "  取值：${_override_one}\n"
                    "  该变量一旦非空就不再自动探测，也不会退回编译下层源码。\n"
                    "  请改成正确路径，或把它置空后改用自动探测。")
            endif()
        endif()

        # ② 确定性定位：只认与当前配置对应的构建树
        #    旧实现会在 x64-Debug 缺失时扫描全部构建树取时间戳最新的一份，双树并存
        #    时会静默拿到另一配置的库（/MDd 库混入 /MD 目标，出 LNK4098 甚至堆损坏）。
        #    版次锚点落地后，跨配置混链必然在链接期失败，此处不再猜测：
        #    按配置取固定路径，缺失即进入 ③ 报错。
        #    多配置生成器在配置期没有 CMAKE_BUILD_TYPE，取 Debug 作为默认项；
        #    真正的分配置库由调用方用 IMPORTED_LOCATION_<CONFIG> 覆盖。
        if("${_lib_file}" STREQUAL "")
            if("${CMAKE_BUILD_TYPE}" STREQUAL "")
                set(_cfg "Debug")
            else()
                set(_cfg "${CMAKE_BUILD_TYPE}")
            endif()
            set(_candidate "${_lib_dir}/out/build/x64-${_cfg}/lib/${_lib_name}.lib")
            if(EXISTS "${_candidate}")
                set(_lib_file "${_candidate}")
            endif()
        endif()

        # ③ 都没有：硬失败，不回退编源码
        if("${_lib_file}" STREQUAL "")
            message(FATAL_ERROR
                "接入下层：找不到 ${_lib_name} 的静态库 ${_lib_name}.lib\n"
                "  查找位置：${_lib_dir}/out/build/x64-<当前配置>/lib/\n"
                "            （不再回退到其它配置的构建树，请构建对应的配置树）\n"
                "  本函数不会退回编译下层源码，请先构建产出该库的下层：\n"
                "      cmake -S \"${_lib_dir}\" -B \"${_lib_dir}/out/build/x64-Debug\" -G Ninja\n"
                "      cmake --build \"${_lib_dir}/out/build/x64-Debug\"\n"
                "  或显式指定库路径：\n"
                "      cmake -S <本层目录> -B <构建目录> -D${override_var}=<与库数等长的分号列表>")
        endif()

        # 层内私有第三方静态库：相对已解析库目录（构建树 lib/ 或缓存 lib/）
        if(_link_rel_libs)
            get_filename_component(_resolved_lib_dir "${_lib_file}" DIRECTORY)
            foreach(_rel IN LISTS _link_rel_libs)
                list(APPEND _link_libs "${_resolved_lib_dir}/${_rel}")
            endforeach()
        endif()

        if(NOT TARGET ${_lib_name})
            add_library(${_lib_name} STATIC IMPORTED GLOBAL)
        endif()
        set_target_properties(${_lib_name} PROPERTIES IMPORTED_LOCATION "${_lib_file}")
        set_target_properties(${_lib_name} PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${_include_dirs}"
            INTERFACE_COMPILE_DEFINITIONS "${_compile_defs}"
            INTERFACE_LINK_LIBRARIES "${_link_libs};${_system_libs}"
        )

        # ---------- 版次锚点注入 ----------
        # 快照里若有锚点头，就把它做成每个消费 TU 的强制前置包含：
        # 头与静态库不同版次时锚点符号对不上，链接期直接 LNK2019。
        # 说明：锚点头由下层构建期生成，随头快照一起发布；它已做 C / C++ 双兼容，
        #       因此纯 C 源（如渲染层就地编入的 SDL3）被强灌也不会编译失败。
        #       没有锚点的第三方库（或尚未接入锚点的旧快照）不受影响，按原样接入。
        get_filename_component(_lib_build_dir "${_lib_file}/../.." ABSOLUTE)
        file(TO_CMAKE_PATH "${_lib_build_dir}/include" _snapshot_root)
        file(GLOB_RECURSE _anchor_headers "${_snapshot_root}/Engine/*版本锚点.h")
        foreach(_anchor IN LISTS _anchor_headers)
            if(MSVC)
                set_property(TARGET ${_lib_name} APPEND PROPERTY
                    INTERFACE_COMPILE_OPTIONS "/FI${_anchor}")
            else()
                set_property(TARGET ${_lib_name} APPEND PROPERTY
                    INTERFACE_COMPILE_OPTIONS "-include" "${_anchor}")
            endif()
            message(STATUS "接入下层：${_layer_name} → 版次锚点 ${_anchor}")
        endforeach()

        # ---------- 分配置锚点（多配置生成器） ----------
        # 调用方提供 <覆盖变量>_DEBUG / <覆盖变量>_RELEASE 时，按 $<CONFIG> 分别强制包含
        # 对应版本的锚点头；否则由单个 IMPORTED_LOCATION 派生的锚点会被所有配置共用
        # （Release 会拿到 Debug 锚点，链接期符号对不上）。
        # 两个变量与 OUT_LIB 同构：可以是分号列表，按当前库下标取值。
        set(_byjy_lib_debug "")
        set(_byjy_lib_release "")
        if(DEFINED ${override_var}_DEBUG)
            set(_byjy_override_debug "${${override_var}_DEBUG}")
            list(LENGTH _byjy_override_debug _byjy_debug_count)
            if(_byjy_debug_count GREATER _idx)
                list(GET _byjy_override_debug ${_idx} _byjy_lib_debug)
            endif()
        endif()
        if(DEFINED ${override_var}_RELEASE)
            set(_byjy_override_release "${${override_var}_RELEASE}")
            list(LENGTH _byjy_override_release _byjy_release_count)
            if(_byjy_release_count GREATER _idx)
                list(GET _byjy_override_release ${_idx} _byjy_lib_release)
            endif()
        endif()
        if(MSVC AND NOT "${_byjy_lib_debug}" STREQUAL "" AND NOT "${_byjy_lib_release}" STREQUAL "")
            set(_byjy_anchor_expr "")
            foreach(_byjy_cfg IN ITEMS DEBUG RELEASE)
                if("${_byjy_cfg}" STREQUAL "DEBUG")
                    set(_byjy_cfg_lib "${_byjy_lib_debug}")
                else()
                    set(_byjy_cfg_lib "${_byjy_lib_release}")
                endif()
                # 优先用调用方给出的分配置头快照根（VS 构建树布局与 Ninja 不同，不能靠库路径反推）
                set(_byjy_cfg_inc "")
                if(DEFINED ${override_var}_INCLUDE_${_byjy_cfg})
                    set(_byjy_inc_list "${${override_var}_INCLUDE_${_byjy_cfg}}")
                    list(LENGTH _byjy_inc_list _byjy_inc_count)
                    if(_byjy_inc_count GREATER _idx)
                        list(GET _byjy_inc_list ${_idx} _byjy_cfg_inc)
                    endif()
                endif()
                if("${_byjy_cfg_inc}" STREQUAL "")
                    get_filename_component(_byjy_cfg_build "${_byjy_cfg_lib}/../.." ABSOLUTE)
                    file(TO_CMAKE_PATH "${_byjy_cfg_build}/include" _byjy_cfg_inc)
                endif()
                file(GLOB_RECURSE _byjy_cfg_anchors "${_byjy_cfg_inc}/Engine/*版本锚点.h")
                foreach(_byjy_one IN LISTS _byjy_cfg_anchors)
                    list(APPEND _byjy_anchor_expr "$<$<CONFIG:${_byjy_cfg}>:/FI${_byjy_one}>")
                endforeach()
            endforeach()
            # RelWithDebInfo / MinSizeRel 复用 Release 锚点（_byjy_cfg_inc 此时即 Release 的头快照根）
            file(GLOB_RECURSE _byjy_rel_anchors "${_byjy_cfg_inc}/Engine/*版本锚点.h")
            foreach(_byjy_one IN LISTS _byjy_rel_anchors)
                list(APPEND _byjy_anchor_expr "$<$<CONFIG:RelWithDebInfo>:/FI${_byjy_one}>")
                list(APPEND _byjy_anchor_expr "$<$<CONFIG:MinSizeRel>:/FI${_byjy_one}>")
            endforeach()
            if(_byjy_anchor_expr)
                set_property(TARGET ${_lib_name} PROPERTY
                    INTERFACE_COMPILE_OPTIONS "${_byjy_anchor_expr}")
                message(STATUS "接入下层：${_layer_name} → 版次锚点按 $<CONFIG> 分别注入")
            endif()
        endif()

        message(STATUS "接入下层：${_layer_name} → ${_lib_name}\n"
                       "          库文件：${_lib_file}")
        math(EXPR _idx "${_idx}+1")
    endforeach()
endfunction()

# -----------------------------------------------------------------------------
# 下层头快照根解析 —— 由「已接入的导入目标」反推其构建目录里的头快照根
# -----------------------------------------------------------------------------
# 用法
#     byjy_tou_kuaizhao_gen(<结果变量> <导入目标名>)
#
# 行为
#     取 <导入目标> 的 IMPORTED_LOCATION（<下层构建目录>/lib/<库名>.lib），
#     上溯两级得构建目录，拼接 /include 即头快照根；目录不存在即 FATAL_ERROR
#     （提示先构建产出该快照的下层），不静默退回源码树。
#
# 为什么消费层要把快照根显式列进自己的包含目录，而不是改导入目标的对外面
#     对外接口里的「项目根」是 Engine/... 的前缀解析根，但它同时也能解析到
#     引擎源码树里的同名头。若把它交给「导入目标」传递，CMake 会把它排进
#     /external:I 组；而目标自身的包含目录（-I）恒在该组之前 —— 所以只要把
#     快照根作为自身包含目录列出，它就一定先于「项目根」命中，无需改动导入目标。
#     反过来，若改成「把导入目标里的项目根换成快照根」，项目根就只剩自身包含
#     目录这一个来源、反而排到了快照之前，快照会被旁路。
# -----------------------------------------------------------------------------
function(byjy_tou_kuaizhao_gen out_var imported_target)
    if(NOT TARGET ${imported_target})
        message(FATAL_ERROR "头快照解析：导入目标 ${imported_target} 不存在")
    endif()

    get_target_property(_lib_file ${imported_target} IMPORTED_LOCATION)
    get_filename_component(_build_dir "${_lib_file}/../.." ABSOLUTE)
    set(_snapshot "${_build_dir}/include")

    if(NOT IS_DIRECTORY "${_snapshot}")
        message(FATAL_ERROR
            "头快照解析：找不到 ${imported_target} 的头快照目录\n"
            "  期望位置：${_snapshot}\n"
            "  该目录由下层构建时导出，请先构建产出它的下层：\n"
            "      cmake --build <下层目录>/out/build/x64-Debug")
    endif()

    set(${out_var} "${_snapshot}" PARENT_SCOPE)
    message(STATUS "头快照解析：${imported_target} → ${_snapshot}")
endfunction()

# -----------------------------------------------------------------------------
# 版次锚点生成（单配置 / 多配置通用）
#   byjy_shengcheng_anchor(<层名> <层标识> <项目根> <镜像目录> <哈希目录>
#                          <输出CPP列表变量> <输出锚点头变量> [依赖头文件...])
#
# 行为
#   按当前生成器的配置集合逐个生成 版本锚点.h/.cpp：
#     单配置：<构建树>/生成/<配置>/版本锚点.*
#     多配置：<构建树>/生成/<Debug|Release|...>/版本锚点.*
#   把全部 .cpp 通过 <输出CPP列表变量> 返回给调用方加入目标；
#   <输出锚点头变量> 返回 "$<CONFIG>/版本锚点.h" 形式的路径，供头快照目标按配置取用。
#   多配置下每个配置的锚点符号都能编进库，消费方按自身配置引用对应符号。
# -----------------------------------------------------------------------------
function(byjy_shengcheng_anchor _layer _token _src_root _mirror_dirs _hash_dirs
        _out_cpp_list _out_anchor_h)
    set(_anchor_dir "${CMAKE_BINARY_DIR}/生成")

    # 生成器配置集合：多配置取 CMAKE_CONFIGURATION_TYPES，单配置取 CMAKE_BUILD_TYPE
    if(CMAKE_CONFIGURATION_TYPES)
        set(_cfgs ${CMAKE_CONFIGURATION_TYPES})
    else()
        set(_cfgs "${CMAKE_BUILD_TYPE}")
    endif()

    set(_cpp_list "")
    foreach(_cfg IN LISTS _cfgs)
        set(_h "${_anchor_dir}/${_cfg}/版本锚点.h")
        set(_cpp "${_anchor_dir}/${_cfg}/版本锚点.cpp")

        # 哈希目录以单个带引号参数传递
        # _hash_dirs 是分号列表；若写成未加引号的 ${_hash_args}，CMake 会按列表展开成
        # 多个命令行参数，脚本只把第一个目录当作 HASH_DIRS（其余被忽略），
        # 导致锚点只覆盖第一个目录。空列表显式回退到 MIRROR_DIRS。
        set(_hash_dirs_effective "${_hash_dirs}")
        if("${_hash_dirs_effective}" STREQUAL "")
            set(_hash_dirs_effective "${_mirror_dirs}")
        endif()

        add_custom_command(
            OUTPUT "${_h}" "${_cpp}"
            COMMAND "${CMAKE_COMMAND}"
                "-DSRC_ROOT=${_src_root}"
                "-DMIRROR_DIRS=${_mirror_dirs}"
                "-DHASH_DIRS=${_hash_dirs_effective}"
                "-DBUILD_TYPE=${_cfg}"
                "-DOUT_H=${_h}"
                "-DOUT_CPP=${_cpp}"
                "-DLAYER_TOKEN=${_token}"
                -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/生成版本锚点.cmake"
            DEPENDS ${ARGN} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/生成版本锚点.cmake"
            COMMENT "生成 ${_layer} 版次锚点（${_cfg}）"
            VERBATIM
        )
        set_source_files_properties("${_cpp}" PROPERTIES GENERATED TRUE)
        list(APPEND _cpp_list "${_cpp}")
    endforeach()

    set(${_out_cpp_list} "${_cpp_list}" PARENT_SCOPE)
    set(${_out_anchor_h} "${_anchor_dir}/$<CONFIG>/版本锚点.h" PARENT_SCOPE)
endfunction()

# -----------------------------------------------------------------------------
# 版本解析 + 接入（主层构建用）
#   byjy_jiexi_jieru(<标签> <层名> <层标识> <层目录> <对外接口前缀> <覆盖变量名>)
#
# 输出（调用方作用域）
#   <前缀>_LIB_Debug / _Release        该层分配置静态库路径
#   <前缀>_SNAPSHOT_Debug / _Release   该层分配置头快照根
#   <前缀>_VERSION_Debug / _Release    该层分配置版本哈希
#   <前缀>_SNAPSHOT                    $<CONFIG> 选中的头快照根（生成器表达式）
#   <覆盖变量名>                        当前配置的库路径（供导入函数短路自动探测）
#   <覆盖变量名>_DEBUG / _RELEASE       分配置库路径（供锚点按配置注入）
#   <覆盖变量名>_INCLUDE_DEBUG / _RELEASE
#   BYJY_RESOLVED_VERSION_<层名>_<配置> / BYJY_RESOLVED_ROOT_<层名>_<配置>
#
# 行为
#   1) 覆盖变量非空 → 两配置共用该库；为空 → 按版本锁逐配置解析；
#   2) 建立 <层名> 导入静态库目标，并把分配置库位置与版次锚点挂上去；
#   3) 快照根缺失时由导入目标反推，缺 Release 时复用 Debug。
# -----------------------------------------------------------------------------
function(byjy_jiexi_jieru _label _layer_name _token _layer_dir _prefix _override_var)
    set(_override "${${_override_var}}")

    if("${_override}" STREQUAL "")
        # 锁空跟随最新构建树，锁非空取版本缓存；Debug / Release 各算一份
        byjy_banben_jiexi_shuang("${_layer_name}" "${_token}" "${_layer_dir}"
            "${_prefix}_LIB" "${_prefix}_SNAPSHOT" "${_prefix}_VERSION")

        # 单配置生成器取当前配置；多配置生成器稍后由分配置位置覆盖
        if("${CMAKE_BUILD_TYPE}" STREQUAL "Release"
           OR "${CMAKE_BUILD_TYPE}" STREQUAL "RelWithDebInfo"
           OR "${CMAKE_BUILD_TYPE}" STREQUAL "MinSizeRel")
            set(_current "${${_prefix}_LIB_Release}")
        else()
            set(_current "${${_prefix}_LIB_Debug}")
        endif()
    else()
        # 手工覆盖：两配置共用同一份库，快照根稍后由导入目标反推
        set("${_prefix}_LIB_Debug" "${_override}")
        set("${_prefix}_LIB_Release" "${_override}")
        set("${_prefix}_SNAPSHOT_Debug" "")
        set("${_prefix}_SNAPSHOT_Release" "")
        set("${_prefix}_VERSION_Debug" "")
        set("${_prefix}_VERSION_Release" "")
        set(_current "${_override}")
    endif()

    # 供导入函数短路自动探测，并给锚点注入提供分配置库与快照根。
    # 必须在「本函数作用域」也赋值：byjy_jieru_xiaceng() 由本函数直接调用，
    # 只能看到本函数作用域的变量；只写 PARENT_SCOPE 会被同名缓存变量（通常为空）
    # 顶掉，导致锁定版本被构建树里的库替换。
    set("${_override_var}" "${_current}")
    set("${_override_var}_DEBUG" "${${_prefix}_LIB_Debug}")
    set("${_override_var}_RELEASE" "${${_prefix}_LIB_Release}")
    set("${_override_var}_INCLUDE_DEBUG" "${${_prefix}_SNAPSHOT_Debug}")
    set("${_override_var}_INCLUDE_RELEASE" "${${_prefix}_SNAPSHOT_Release}")

    # 同时回传调用方作用域，供后续代码与排查使用
    set("${_override_var}" "${_current}" PARENT_SCOPE)
    set("${_override_var}_DEBUG" "${${_prefix}_LIB_Debug}" PARENT_SCOPE)
    set("${_override_var}_RELEASE" "${${_prefix}_LIB_Release}" PARENT_SCOPE)
    set("${_override_var}_INCLUDE_DEBUG" "${${_prefix}_SNAPSHOT_Debug}" PARENT_SCOPE)
    set("${_override_var}_INCLUDE_RELEASE" "${${_prefix}_SNAPSHOT_Release}" PARENT_SCOPE)

    byjy_jieru_xiaceng("${_layer_dir}/cmake/对外接口.cmake"
        "${_prefix}" "${_override_var}")

    # 多配置：逐配置设置导入库位置（单配置生成器忽略这些属性）
    foreach(_cfg IN ITEMS DEBUG RELEASE)
        if("${_cfg}" STREQUAL "DEBUG")
            set(_cfg_lib "${${_prefix}_LIB_Debug}")
        else()
            set(_cfg_lib "${${_prefix}_LIB_Release}")
        endif()
        if(NOT "${_cfg_lib}" STREQUAL "" AND EXISTS "${_cfg_lib}")
            set_target_properties(${_layer_name} PROPERTIES
                IMPORTED_LOCATION_${_cfg} "${_cfg_lib}")
        endif()
    endforeach()
    if(EXISTS "${${_prefix}_LIB_Release}")
        set_target_properties(${_layer_name} PROPERTIES
            IMPORTED_LOCATION_RELWITHDEBINFO "${${_prefix}_LIB_Release}"
            IMPORTED_LOCATION_MINSIZEREL "${${_prefix}_LIB_Release}")
    endif()

    # 手工覆盖 / 仅解析出单配置时：快照根由导入目标反推，并补齐成双配置同一份
    if(NOT DEFINED ${_prefix}_SNAPSHOT_Debug OR "${${_prefix}_SNAPSHOT_Debug}" STREQUAL "")
        byjy_tou_kuaizhao_gen("${_prefix}_SNAPSHOT_Debug" "${_layer_name}")
    endif()
    if(NOT DEFINED ${_prefix}_SNAPSHOT_Release OR "${${_prefix}_SNAPSHOT_Release}" STREQUAL "")
        set("${_prefix}_SNAPSHOT_Release" "${${_prefix}_SNAPSHOT_Debug}")
    endif()

    # 对外输出解析结果
    set("${_prefix}_SNAPSHOT"
        "$<IF:$<CONFIG:Debug>,${${_prefix}_SNAPSHOT_Debug},${${_prefix}_SNAPSHOT_Release}>" PARENT_SCOPE)
    foreach(_cfg IN ITEMS Debug Release)
        set("${_prefix}_LIB_${_cfg}" "${${_prefix}_LIB_${_cfg}}" PARENT_SCOPE)
        set("${_prefix}_SNAPSHOT_${_cfg}" "${${_prefix}_SNAPSHOT_${_cfg}}" PARENT_SCOPE)
        set("${_prefix}_VERSION_${_cfg}" "${${_prefix}_VERSION_${_cfg}}" PARENT_SCOPE)
        set(BYJY_RESOLVED_VERSION_${_layer_name}_${_cfg}
            "${BYJY_RESOLVED_VERSION_${_layer_name}_${_cfg}}" PARENT_SCOPE)
        set(BYJY_RESOLVED_ROOT_${_layer_name}_${_cfg}
            "${BYJY_RESOLVED_ROOT_${_layer_name}_${_cfg}}" PARENT_SCOPE)
        set(BYJY_RESOLVED_INC_${_layer_name}_${_cfg}
            "${BYJY_RESOLVED_INC_${_layer_name}_${_cfg}}" PARENT_SCOPE)
    endforeach()

    message(STATUS "接入：${_label} / ${_layer_name} → ${_current}")
endfunction()

# -----------------------------------------------------------------------------
# 直接导入某层构建树里的库（层内测试工程用）
#   byjy_jieru_yigoujian(<层名> <层目录> <对外接口前缀> <库路径> [额外依赖目标...])
#
# 与 byjy_jiexi_jieru 的区别
#   不做版本锁解析、不读头快照、不注入版次锚点：测试工程直接编译本层源码头，
#   链接同一构建树里刚产出的静态库，从而与源码始终同版次。
#
# 行为
#   1) include <层目录>/cmake/对外接口.cmake，并把六个 OUT_* 变量回传给调用方；
#   2) 建立 <层名> 导入静态库目标，挂上包含目录 / 编译定义 / 第三方与系统库；
#   3) ARGN 里的目标作为额外依赖挂到 INTERFACE（如 System 依赖 Foundation）。
# -----------------------------------------------------------------------------
function(byjy_jieru_yigoujian _layer_name _layer_dir _prefix _lib_path)
    include("${_layer_dir}/cmake/对外接口.cmake")

    # 对外面的六个变量回传给调用方，供测试工程自身设置包含根
    foreach(_suffix IN ITEMS OUT_LIB OUT_LIBDIR OUT_INC OUT_DEF OUT_LINK OUT_LINK_REL OUT_SYS)
        set("${_prefix}_${_suffix}" "${${_prefix}_${_suffix}}" PARENT_SCOPE)
    endforeach()

    if(NOT TARGET ${_layer_name})
        add_library(${_layer_name} STATIC IMPORTED)
    endif()
    set_target_properties(${_layer_name} PROPERTIES IMPORTED_LOCATION "${_lib_path}")
    target_include_directories(${_layer_name} INTERFACE ${${_prefix}_OUT_INC})
    if(NOT "${${_prefix}_OUT_DEF}" STREQUAL "")
        target_compile_definitions(${_layer_name} INTERFACE ${${_prefix}_OUT_DEF})
    endif()
    set(_byjy_link_list "${${_prefix}_OUT_LINK}")
    get_filename_component(_byjy_lib_dir "${_lib_path}" DIRECTORY)
    foreach(_rel IN LISTS ${_prefix}_OUT_LINK_REL)
        list(APPEND _byjy_link_list "${_byjy_lib_dir}/${_rel}")
    endforeach()
    if(NOT "${_byjy_link_list}" STREQUAL "")
        target_link_libraries(${_layer_name} INTERFACE ${_byjy_link_list})
    endif()
    if(NOT "${${_prefix}_OUT_SYS}" STREQUAL "")
        target_link_libraries(${_layer_name} INTERFACE ${${_prefix}_OUT_SYS})
    endif()

    # 额外依赖目标（容器层先建，再挂依赖）
    foreach(_dep IN LISTS ARGN)
        target_link_libraries(${_layer_name} INTERFACE ${_dep})
    endforeach()
endfunction()