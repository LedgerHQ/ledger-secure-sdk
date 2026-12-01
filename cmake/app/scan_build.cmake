#######################################################################
#     Configure and build the app, run by the scan-build target       #
#######################################################################
# Needs SRC, BIN, CACHE, GENERATOR and TOOLCHAIN; scan-build provides CC in the environment.
file(READ ${CACHE} _cache)
string(REPLACE ";" "\;" _cache "${_cache}")
string(REPLACE "\n" ";" _lines "${_cache}")

# Same configuration as the calling build, so the analysis matches the real app.
set(_init "")
foreach(_line IN LISTS _lines)
    if(NOT _line MATCHES "^([A-Za-z0-9_.+-]+):(BOOL|STRING|PATH|FILEPATH|UNINITIALIZED)=(.*)$")
        continue()
    endif()
    set(_name ${CMAKE_MATCH_1})
    set(_type ${CMAKE_MATCH_2})
    set(_value "${CMAKE_MATCH_3}")
    if(_name MATCHES "^CMAKE_"
       AND NOT _name MATCHES "^CMAKE_(BUILD_TYPE|EXPORT_COMPILE_COMMANDS)$"
       AND NOT _name MATCHES "^CMAKE_((C|CXX|ASM)_FLAGS|(EXE|SHARED|MODULE|STATIC)_LINKER_FLAGS)(_[A-Za-z0-9_]+)?$")
        continue()
    endif()
    if(_type STREQUAL "UNINITIALIZED")
        set(_type STRING)
    endif()
    string(APPEND _init "set(${_name} [==[${_value}]==] CACHE ${_type} \"\" FORCE)\n")
endforeach()
file(MAKE_DIRECTORY ${BIN})
file(WRITE ${BIN}/scan_init.cmake "${_init}")

execute_process(
    COMMAND ${CMAKE_COMMAND} -S ${SRC} -B ${BIN} -G ${GENERATOR} -C ${BIN}/scan_init.cmake
            -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN} -DLEDGER_CLANG_CC=$ENV{CC}
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(
    COMMAND ${CMAKE_COMMAND} --build ${BIN} --clean-first --parallel
    COMMAND_ERROR_IS_FATAL ANY)
