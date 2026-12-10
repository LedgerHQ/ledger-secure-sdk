include_guard()

add_library(macros INTERFACE)

string(FIND "${CMAKE_SOURCE_DIR}" "${BOLOS_SDK}/fuzzing/" _SDK_FUZZ_PREFIX_POS)

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/app/list_defines.cmake)

# SDK targets use the SDK reference profile. Apps with a Makefile keep using
# their own profile, and apps calling ledger_app() the defines of their own
# configure step; other CMake-only apps adjust the SDK profile via the override lists.
set(DEFINES_MAKEFILE_DIRECTORY "${BOLOS_SDK}/fuzzing/macros")
set(_APP_IS_CMAKE FALSE)
if(_SDK_FUZZ_PREFIX_POS EQUAL -1 AND NOT "${BOLOS_SDK}/fuzzing" STREQUAL "${CMAKE_SOURCE_DIR}")
  if(EXISTS "${APP_BUILD_PATH}/GNUmakefile")
    set(_DEFINES_MAKEFILE "${APP_BUILD_PATH}/GNUmakefile")
  elseif(EXISTS "${APP_BUILD_PATH}/makefile")
    set(_DEFINES_MAKEFILE "${APP_BUILD_PATH}/makefile")
  elseif(EXISTS "${APP_BUILD_PATH}/Makefile")
    set(_DEFINES_MAKEFILE "${APP_BUILD_PATH}/Makefile")
  endif()
  if(_DEFINES_MAKEFILE)
    set(DEFINES_MAKEFILE_DIRECTORY "${APP_BUILD_PATH}")
  elseif(EXISTS "${APP_BUILD_PATH}/CMakeLists.txt")
    ledger_app_is_cmake("${APP_BUILD_PATH}" _APP_IS_CMAKE)
    if(NOT _APP_IS_CMAKE)
      message(STATUS "LedgerFuzz: no app Makefile in ${APP_BUILD_PATH}; using SDK macros and app overrides")
    endif()
  else()
    message(FATAL_ERROR "LedgerFuzz: no Makefile or CMakeLists.txt in ${APP_BUILD_PATH}")
  endif()
endif()

set(APP_CONFIGURE_ARGS "" CACHE STRING
  "Arguments of the app configure step giving the defines, such as -DCOIN=MYCOIN_TESTNET")
if(_APP_IS_CMAKE)
  message(STATUS "LedgerFuzz: using the defines of the CMake app in ${APP_BUILD_PATH}")
  ledger_app_list_defines("${APP_BUILD_PATH}" "${TARGET}" MACRO_LIST ${APP_CONFIGURE_ARGS})
else()
  # `set -o pipefail` so make's exit status is not masked by awk's, and
  # RESULT_VARIABLE so a partial failure is caught: a make that emits some defines
  # and then fails would otherwise produce a truncated macro set and a successful
  # configure. ERROR_VARIABLE so the cause is reported.
  execute_process(
    COMMAND
      bash "-c"
      "set -o pipefail; make list-defines \"BOLOS_SDK=$1\" \"TARGET=$2\" | awk '/DEFINITIONS LIST/{flag=1;next}flag'"
      _ "${BOLOS_SDK}" "${TARGET}"
    WORKING_DIRECTORY "${DEFINES_MAKEFILE_DIRECTORY}"
    OUTPUT_VARIABLE MACRO_OUTPUT
    ERROR_VARIABLE MACRO_STDERR
    RESULT_VARIABLE MACRO_STATUS
    OUTPUT_STRIP_TRAILING_WHITESPACE)

  if(NOT MACRO_STATUS EQUAL 0)
    message(FATAL_ERROR
      "'make list-defines' failed (status ${MACRO_STATUS}) in ${DEFINES_MAKEFILE_DIRECTORY}.\n"
      "A partial macro extraction would silently fuzz a different configuration.\n"
      "--- stderr ---\n${MACRO_STDERR}")
  endif()
  if(NOT MACRO_OUTPUT)
    message(FATAL_ERROR "'make list-defines' produced no definitions in ${DEFINES_MAKEFILE_DIRECTORY}")
  endif()

  # Re-run CMake when the selected Makefile changes.
  if(NOT _DEFINES_MAKEFILE)
    set(_DEFINES_MAKEFILE "${DEFINES_MAKEFILE_DIRECTORY}/Makefile")
  endif()
  set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${_DEFINES_MAKEFILE}")

  string(REPLACE "\n" ";" MACRO_LIST "${MACRO_OUTPUT}")
endif()

# Re-run CMake when any override list changes.
set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_LIST_DIR}/add_macros.txt"
  "${CMAKE_CURRENT_LIST_DIR}/exclude_macros.txt")

# CONFIGURE_DEPENDS also notices when either optional app file is added or removed.
file(GLOB _APP_MACRO_FILES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/macros/add_macros.txt"
  "${CMAKE_SOURCE_DIR}/macros/exclude_macros.txt")
set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${_APP_MACRO_FILES})

set(ADD_MACRO_FILE "${CMAKE_CURRENT_LIST_DIR}/add_macros.txt")
if(EXISTS "${ADD_MACRO_FILE}")
  file(STRINGS "${ADD_MACRO_FILE}" ADD_MACRO_LIST)
  list(FILTER ADD_MACRO_LIST EXCLUDE REGEX "^#.*$")
  list(APPEND MACRO_LIST ${ADD_MACRO_LIST})
endif()

set(_APP_ADD_MACROS "${CMAKE_SOURCE_DIR}/macros/add_macros.txt")
if(EXISTS "${_APP_ADD_MACROS}")
  file(STRINGS "${_APP_ADD_MACROS}" _ADD_LIST)
  list(FILTER _ADD_LIST EXCLUDE REGEX "^#.*$")
  list(APPEND MACRO_LIST ${_ADD_LIST})
endif()

foreach(_EXCLUDE_FILE
    "${CMAKE_CURRENT_LIST_DIR}/exclude_macros.txt"
    "${CMAKE_SOURCE_DIR}/macros/exclude_macros.txt")
  if(EXISTS "${_EXCLUDE_FILE}")
    file(STRINGS "${_EXCLUDE_FILE}" _EXCLUDE_LIST)
    list(FILTER _EXCLUDE_LIST EXCLUDE REGEX "^#.*$")
    foreach(_EXCL ${_EXCLUDE_LIST})
      list(REMOVE_ITEM MACRO_LIST "${_EXCL}")
    endforeach()
  endif()
endforeach()

target_compile_definitions(macros INTERFACE ${MACRO_LIST})
