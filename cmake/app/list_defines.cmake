#######################################################################
#                    Defines of a CMake application                   #
#######################################################################
# Equivalent of `make list-defines` for an app calling ledger_app(): configures the app
# for <target> without its device toolchain, so a host build such as the fuzzing one can
# reuse the app defines.

# True if <app_dir> is built with CMake: its CMakeLists.txt calls ledger_app().
function(ledger_app_is_cmake app_dir out)
    set(_is_cmake FALSE)
    if(EXISTS ${app_dir}/CMakeLists.txt)
        file(STRINGS ${app_dir}/CMakeLists.txt _calls REGEX "^[ \t]*ledger_app[ \t]*\\(")
        if(_calls)
            set(_is_cmake TRUE)
        endif()
    endif()
    set(${out} ${_is_cmake} PARENT_SCOPE)
endfunction()

# Cache variables of a configure preset of LedgerPresets.json, as set() commands.
function(_ledger_preset_cache_script presets name out)
    set(_script "")
    string(JSON _count LENGTH "${presets}" configurePresets)
    math(EXPR _last "${_count} - 1")
    foreach(_i RANGE ${_last})
        string(JSON _name GET "${presets}" configurePresets ${_i} name)
        if(NOT _name STREQUAL name)
            continue()
        endif()
        string(JSON _vars ERROR_VARIABLE _err GET "${presets}" configurePresets ${_i} cacheVariables)
        if(_err)
            break()
        endif()
        string(JSON _var_count LENGTH "${_vars}")
        math(EXPR _var_last "${_var_count} - 1")
        foreach(_j RANGE ${_var_last})
            string(JSON _key MEMBER "${_vars}" ${_j})
            string(JSON _value GET "${_vars}" ${_key})
            string(APPEND _script "set(${_key} [==[${_value}]==] CACHE STRING \"\")\n")
        endforeach()
        set(${out} "${_script}" PARENT_SCOPE)
        return()
    endforeach()
    message(FATAL_ERROR "No cache variables for preset '${name}' in LedgerPresets.json")
endfunction()

# Sets <out> to the defines of the app in <app_dir> built for <target>, one per list item.
# Extra arguments are passed to the app configure step, e.g. -DCHAIN=ethereum.
function(ledger_app_list_defines app_dir target out)
    get_filename_component(_sdk_dir ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.. ABSOLUTE)
    file(READ ${_sdk_dir}/cmake/presets/LedgerPresets.json _presets)
    _ledger_preset_cache_script("${_presets}" ledger-base _base)
    _ledger_preset_cache_script("${_presets}" ledger-target-${target} _target)

    # Preset values are lists: an initial cache keeps them whole. A fresh cache picks up
    # preset changes; the Makefile generator lists the configure inputs.
    set(_bin_dir ${CMAKE_BINARY_DIR}/_ledger_app_defines/${target})
    file(WRITE ${_bin_dir}-cache.cmake "${_base}${_target}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env BOLOS_SDK=${_sdk_dir}
                ${CMAKE_COMMAND} --fresh -G "Unix Makefiles" -S ${app_dir} -B ${_bin_dir}
                -C ${_bin_dir}-cache.cmake -DLEDGER_DEVICE_BUILD=OFF -DBUILD_UNIT_TESTS=OFF ${ARGN}
        OUTPUT_VARIABLE _output
        ERROR_VARIABLE _output
        RESULT_VARIABLE _status)
    if(NOT _status EQUAL 0 OR NOT EXISTS ${_bin_dir}/app_defines.txt)
        message(FATAL_ERROR "Cannot configure the app in ${app_dir} for '${target}':\n${_output}")
    endif()

    file(STRINGS ${_bin_dir}/app_defines.txt _defines)
    if(NOT _defines)
        message(FATAL_ERROR "No defines for the app in ${app_dir}")
    endif()
    # Re-run the caller configure step when an input of the app configure step changes.
    include(${_bin_dir}/CMakeFiles/Makefile.cmake)
    set(_inputs ${_sdk_dir}/cmake/presets/LedgerPresets.json)
    foreach(_file IN LISTS CMAKE_MAKEFILE_DEPENDS)
        cmake_path(ABSOLUTE_PATH _file BASE_DIRECTORY ${_bin_dir})
        cmake_path(IS_PREFIX _bin_dir "${_file}" _generated)
        cmake_path(IS_PREFIX CMAKE_ROOT "${_file}" _cmake_module)
        if(NOT _generated AND NOT _cmake_module)
            list(APPEND _inputs ${_file})
        endif()
    endforeach()
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_inputs})
    set(${out} "${_defines}" PARENT_SCOPE)
endfunction()
