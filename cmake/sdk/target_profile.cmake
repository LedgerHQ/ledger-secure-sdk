#######################################################################
#                          Ledger target profile                      #
#######################################################################
# The device description (TARGET, LEDGER_TARGET_*) comes from the ledger-target-* presets.
# TARGET is also an if() operator: always test it as "${TARGET}".
if("${TARGET}" STREQUAL "" OR NOT DEFINED LEDGER_TARGET_DEFS)
    message(FATAL_ERROR "No device description: configure with a preset")
endif()

# Cached, for ledger_app() which runs in the app scope.
string(TOUPPER "TARGET_${TARGET}" _target_name)
set(TARGET_NAME ${_target_name} CACHE INTERNAL "Target name, as in Makefile.target")

# Same value as the Makefile build.
file(STRINGS ${LEDGER_SDK_ROOT}/Makefile.defines _api_level_line REGEX "^API_LEVEL *:=")
string(REGEX MATCH "[0-9]+" _api_level "${_api_level_line}")
set(LEDGER_API_LEVEL ${_api_level} CACHE STRING "API level exposed to the app")
set(LEDGER_APPVERSION ""   CACHE STRING "Application version string")
if(NOT LEDGER_APPVERSION)
    if(NOT "${LEDGER_APP_VERSION_SUFFIX}" MATCHES "^([-+][0-9A-Za-z.+-]+)?$")
        message(FATAL_ERROR "ledger_app: invalid VERSION_SUFFIX '${LEDGER_APP_VERSION_SUFFIX}', must start with '-' or '+', then [0-9A-Za-z.+-]")
    endif()
    set(LEDGER_APPVERSION "${CMAKE_PROJECT_VERSION}${LEDGER_APP_VERSION_SUFFIX}")
endif()
# Resolved value, for ledger_app() which runs in the app scope.
set(LEDGER_APP_VERSION "${LEDGER_APPVERSION}" CACHE INTERNAL "Application version")

# From the environment by default, overridable by a preset.
set(LEDGER_APPNAME "$ENV{APPNAME}" CACHE STRING "Application name")

#######################################################################
#                           Feature options                           #
#######################################################################
option(ENABLE_ADDRESS_BOOK "Build with the address book feature" OFF)
option(ENABLE_ADDRESS_BOOK_LEDGER_ACCOUNT "Address book for Ledger accounts" OFF)
option(ENABLE_TX_CHECK "Build with the Transaction Check feature (wallet-size screens only)" OFF)
option(ENABLE_TX_CHECK_APDU "Transaction Check generic APDU (CLA 0xB0, INS 0x11)" ON)
option(ENABLE_GATING "Build with the Gating feature" OFF)
option(ENABLE_GATING_APDU "Gating generic APDU (CLA 0xB0, INS 0x12)" ON)
option(ENABLE_BLUETOOTH "Build with BLE support" OFF)
option(ENABLE_NFC "Build with NFC support" OFF)
option(ENABLE_NFC_READER "Build with the NFC reader" OFF)
option(ENABLE_DYNAMIC_ALLOC "Build with the dynamic allocator (lib_alloc)" OFF)
option(ENABLE_LISTS_LIBRARY "Build with the linked-list library (lib_lists)" OFF)
option(ENABLE_TLV_LIBRARY "Build with the TLV library (lib_tlv)" OFF)
option(ENABLE_BIP44_LIBRARY "Build with the BIP44 standard paths (libraries/data/bip44)" OFF)
option(ENABLE_BASE64_LIBRARY "Build with the Base64 codec (libraries/data/base64)" OFF)
option(ENABLE_BECH32_LIBRARY "Build with the Bech32 codec (libraries/data/bech32)" OFF)
option(ENABLE_RLP_LIBRARY "Build with the RLP codec (libraries/data/rlp)" OFF)
option(ENABLE_BIGINT_LIBRARY "Build with the 128 and 256-bit integers (libraries/data/bigint)" OFF)
option(ENABLE_PKI_LIBRARY "Build with the PKI library (lib_pki)" OFF)
option(ENABLE_USB_CCID "Build with the USB CCID class (lib_ccid)" OFF)
option(ENABLE_USB_HIDKBD "Build with the USB HID keyboard class" OFF)
option(ENABLE_RSA "Build with the RSA software implementation (lib_cxng)" OFF)
option(ENABLE_NBGL_QRCODE "NBGL QR code support" OFF)
option(ENABLE_NBGL_KEYBOARD "NBGL keyboard support" OFF)
option(ENABLE_NBGL_KEYPAD "NBGL keypad support" OFF)

option(ENABLE_SWAP "Build with the swap feature" OFF)
option(ENABLE_TESTING_SWAP "Build with the swap feature, Speculos only" OFF)

option(ENABLE_APP_STACK_CANARY "Initialize the application stack canary, checked by the OS" OFF)

option(ENABLE_APP_STORAGE "Build with the application storage" OFF)
option(ENABLE_APP_STORAGE_PROP_SETTINGS "App storage holds settings" OFF)
option(ENABLE_APP_STORAGE_PROP_DATA "App storage holds data" OFF)
if(NOT APP_STORAGE_SIZE)
    # One flash page minus its header.
    set(APP_STORAGE_SIZE 480)
endif()

option(DEBUG "Debug build: -Og -g3 and PRINTF over the debug channel" OFF)
option(DEBUG_OVER_USB "PRINTF over USB CDC" OFF)
option(DEBUG_SEMIHOSTED "PRINTF through ARM semihosting (Speculos only)" OFF)
option(DISABLE_DEBUG_LEDGER_ASSERT "No assert display in debug builds" OFF)
option(DISABLE_DEBUG_THROW "No THROW tracing in debug builds" OFF)
option(DEBUG_OS_STACK_CONSUMPTION "Track the stack consumption of the OS" OFF)
option(MEMORY_PROFILING "Trace the dynamic allocator, with DEBUG only" OFF)

option(DISABLE_STANDARD_USB "Drop the USB stack" OFF)
option(DISABLE_STANDARD_WEBUSB "Drop WebUSB" OFF)
option(DISABLE_STANDARD_U2F "Drop the U2F transport" OFF)
option(DISABLE_STANDARD_SNPRINTF "Use newlib's snprintf instead of the SDK one" OFF)
option(DISABLE_STANDARD_SEPROXYHAL "Drop OS_IO_SEPROXYHAL" OFF)
option(DISABLE_STANDARD_APP_SYNC_RAPDU "Drop STANDARD_APP_SYNC_RAPDU" OFF)
option(DISABLE_OS_IO_STACK_USE "Drop USE_OS_IO_STACK" OFF)

if(DEBUG_SEMIHOSTED AND DEBUG_OVER_USB)
    message(FATAL_ERROR "Can't set both DEBUG_SEMIHOSTED & DEBUG_OVER_USB")
endif()

if(DEBUG_OVER_USB)
    if(DEBUG)
        message(FATAL_ERROR "Can't set both DEBUG & DEBUG_OVER_USB")
    endif()
    set(DISABLE_OS_IO_STACK_USE ON)
    if("${TARGET}" STREQUAL "nanos2")
        set(DISABLE_STANDARD_WEBUSB ON)
        set(DISABLE_STANDARD_U2F ON)
    endif()
endif()

# TODO(apollo): no USB device identity
if("${TARGET}" STREQUAL "apollo" AND DISABLE_OS_IO_STACK_USE)
    message(FATAL_ERROR "apollo does not support the application-side USB stack (DISABLE_OS_IO_STACK_USE, DEBUG_OVER_USB)")
endif()

if(ENABLE_ADDRESS_BOOK)
    set(ENABLE_TLV_LIBRARY ON)
endif()

set(LEDGER_FEATURE_TX_CHECK OFF)
if(ENABLE_TX_CHECK AND NOT LEDGER_TARGET_IS_NANO AND NOT "${TARGET}" STREQUAL "apollo")
    set(LEDGER_FEATURE_TX_CHECK ON)
    set(ENABLE_TLV_LIBRARY ON)
    set(ENABLE_PKI_LIBRARY ON)
    set(ENABLE_NBGL_QRCODE ON)
endif()

if(ENABLE_GATING)
    set(ENABLE_TLV_LIBRARY ON)
    set(ENABLE_PKI_LIBRARY ON)
    set(ENABLE_NBGL_QRCODE ON)
endif()

#######################################################################
#                          Resolved features                          #
#######################################################################
set(LEDGER_FEATURE_BLE    OFF)
set(LEDGER_FEATURE_NFC    OFF)
set(LEDGER_FEATURE_QRCODE OFF)

if(ENABLE_BLUETOOTH AND LEDGER_TARGET_HAS_BLE)
    set(LEDGER_FEATURE_BLE ON)
endif()

if(ENABLE_NFC AND LEDGER_TARGET_HAS_NFC)
    set(LEDGER_FEATURE_NFC ON)
endif()

if(ENABLE_NBGL_QRCODE AND LEDGER_TARGET_HAS_QRCODE)
    set(LEDGER_FEATURE_QRCODE ON)
endif()

if(DISABLE_STANDARD_USB)
    set(LEDGER_FEATURE_USB OFF)
else()
    set(LEDGER_FEATURE_USB ON)
endif()
if(DISABLE_STANDARD_U2F)
    set(LEDGER_FEATURE_U2F OFF)
else()
    set(LEDGER_FEATURE_U2F ON)
endif()

#######################################################################
#                          Application flags                          #
#######################################################################
# Same computation as Makefile.standard_app, see include/appflags.h.
option(HAVE_APPLICATION_FLAG_DERIVE_MASTER "APPLICATION_FLAG_DERIVE_MASTER" OFF)
option(HAVE_APPLICATION_FLAG_GLOBAL_PIN "APPLICATION_FLAG_GLOBAL_PIN" OFF)
option(HAVE_APPLICATION_FLAG_BOLOS_SETTINGS "APPLICATION_FLAG_BOLOS_SETTINGS" OFF)
option(HAVE_APPLICATION_FLAG_LIBRARY "APPLICATION_FLAG_LIBRARY" OFF)
option(HAVE_APPLICATION_FLAG_NOT_REVIEWED "APPLICATION_FLAG_NOT_REVIEWED" OFF)
option(HAVE_APPLICATION_FLAG_PRELOADED "APPLICATION_FLAG_PRELOADED" OFF)
set(CUSTOM_APP_FLAGS 0x000 CACHE STRING "Extra application flags")

set(_app_flags 0)
if(HAVE_APPLICATION_FLAG_DERIVE_MASTER)
    math(EXPR _app_flags "${_app_flags} + 0x010")
endif()
if(HAVE_APPLICATION_FLAG_GLOBAL_PIN)
    math(EXPR _app_flags "${_app_flags} + 0x040")
endif()
if(HAVE_APPLICATION_FLAG_BOLOS_SETTINGS OR LEDGER_FEATURE_BLE OR LEDGER_FEATURE_NFC)
    math(EXPR _app_flags "${_app_flags} + 0x200")
endif()
if(HAVE_APPLICATION_FLAG_LIBRARY OR ENABLE_SWAP)
    math(EXPR _app_flags "${_app_flags} + 0x800")
endif()
if(HAVE_APPLICATION_FLAG_NOT_REVIEWED)
    math(EXPR _app_flags "${_app_flags} + 0x20000")
endif()
if(HAVE_APPLICATION_FLAG_PRELOADED)
    math(EXPR _app_flags "${_app_flags} | 0x20")
endif()
math(EXPR _app_flags "${_app_flags} + ${CUSTOM_APP_FLAGS}" OUTPUT_FORMAT HEXADECIMAL)
set(LEDGER_APP_FLAGS ${_app_flags} CACHE INTERNAL "Application flags")

include(${CMAKE_CURRENT_LIST_DIR}/common_defines.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/crypto_defines.cmake)

#######################################################################
#                          SDK metadata                               #
#######################################################################
find_package(Git REQUIRED)

option(SDK_REQUIRE_CLEAN "Fail if the SDK provenance is dirty or unknown" OFF)

execute_process(COMMAND ${GIT_EXECUTABLE} -C ${LEDGER_SDK_ROOT} describe --tags --exact-match --match "v[0-9]*" --dirty
                OUTPUT_VARIABLE LEDGER_SDK_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${LEDGER_SDK_ROOT} describe --always --dirty --exclude "*" --abbrev=40
                OUTPUT_VARIABLE LEDGER_SDK_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)

# Same checks as Makefile.target.
string(REPEAT "[0-9a-f]" 40 _hex40)
if(LEDGER_SDK_VERSION AND NOT LEDGER_SDK_VERSION MATCHES "^v[0-9]+\\.[0-9]+\\.[0-9]+(-[0-9A-Za-z.]+)*$")
    message(FATAL_ERROR "SDK release tag '${LEDGER_SDK_VERSION}' does not match vX.Y.Z[-suffix]")
endif()
if(LEDGER_SDK_HASH AND NOT LEDGER_SDK_HASH MATCHES "^${_hex40}(-dirty)?$")
    message(FATAL_ERROR "SDK commit hash '${LEDGER_SDK_HASH}' has an unexpected format")
endif()

# Files unknown to git also make the SDK dirty.
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${LEDGER_SDK_ROOT} ls-files --others -- "*.[csSh]"
                        ":!:build/" ":!:doc/" ":!:fuzzing/" ":!:tests/" ":!:tools/" ":!:unit-tests/"
                OUTPUT_VARIABLE _untracked OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(_untracked)
    message(WARNING "SDK tree contains source files unknown to git, SDK_VERSION/SDK_HASH marked dirty:\n${_untracked}")
    foreach(_var LEDGER_SDK_VERSION LEDGER_SDK_HASH)
        if(${_var})
            string(REGEX REPLACE "-dirty$" "" ${_var} "${${_var}}")
            string(APPEND ${_var} "-dirty")
        endif()
    endforeach()
endif()

if(SDK_REQUIRE_CLEAN)
    if(NOT LEDGER_SDK_HASH)
        message(FATAL_ERROR "SDK_REQUIRE_CLEAN is set but the SDK provenance cannot be determined")
    endif()
    if(LEDGER_SDK_HASH MATCHES "-dirty$")
        message(FATAL_ERROR "SDK_REQUIRE_CLEAN is set but the SDK tree is dirty")
    endif()
endif()

foreach(_var LEDGER_SDK_VERSION LEDGER_SDK_HASH)
    if(NOT ${_var})
        set(${_var} "None")
    endif()
    # Read by listparams, outside the SDK scope.
    set(${_var} "${${_var}}" CACHE INTERNAL "")
endforeach()

#######################################################################
#                          App metadata                               #
#######################################################################
set(LEDGER_APP_DEFS "")

if(LEDGER_APPVERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    list(APPEND LEDGER_APP_DEFS
        MAJOR_VERSION=${CMAKE_MATCH_1}
        MINOR_VERSION=${CMAKE_MATCH_2}
        PATCH_VERSION=${CMAKE_MATCH_3})
endif()

# Apps only: set by ledger_app().
if(NOT ledger-secure-sdk_IS_TOP_LEVEL)
    # Any owner: safe.directory matches the repository root, not the app directory.
    set(_app_git ${GIT_EXECUTABLE} -c "safe.directory=*" -C "${CMAKE_SOURCE_DIR}")
    set(_author "${LEDGER_APP_AUTHOR}")
    if("${_author}" STREQUAL "")
        message(WARNING "ledger_app: no AUTHOR, APP_METADATA_AUTHOR is \"unknown\"")
        set(_author "unknown")
    endif()
    if("${LEDGER_APP_COPYRIGHT}" STREQUAL "")
        message(WARNING "ledger_app: no COPYRIGHT, APP_METADATA_COPYRIGHT is \"unknown\"")
        set(_copyright "unknown")
    else()
        # Reproducible: SOURCE_DATE_EPOCH, else the app HEAD commit year.
        if(NOT "$ENV{SOURCE_DATE_EPOCH}" STREQUAL "")
            string(TIMESTAMP _year "%Y" UTC)
            set(_git_result 0)
        else()
            execute_process(COMMAND ${_app_git} show -s --format=%cd --date=format:%Y HEAD
                            OUTPUT_VARIABLE _year OUTPUT_STRIP_TRAILING_WHITESPACE
                            RESULT_VARIABLE _git_result ERROR_QUIET)
        endif()
        if(NOT _git_result EQUAL 0 OR NOT _year MATCHES "^[0-9][0-9][0-9][0-9]$")
            message(FATAL_ERROR "ledger_app: COPYRIGHT needs the app git repository, "
                                "or SOURCE_DATE_EPOCH, for the copyright year")
        endif()
        set(_copyright "(c) ${_year} ${LEDGER_APP_COPYRIGHT}")
    endif()
    list(APPEND LEDGER_APP_DEFS
        APP_METADATA_AUTHOR="${_author}"
        APP_METADATA_COPYRIGHT="${_copyright}")
    if(LEDGER_APPVERSION MATCHES "-")
        execute_process(COMMAND ${_app_git} rev-parse --short HEAD
                        OUTPUT_VARIABLE _commit OUTPUT_STRIP_TRAILING_WHITESPACE
                        RESULT_VARIABLE _git_result ERROR_QUIET)
        if(NOT _git_result EQUAL 0 OR "${_commit}" STREQUAL "")
            message(FATAL_ERROR "ledger_app: version '${LEDGER_APPVERSION}' needs the app git repository for GIT_COMMIT")
        endif()
        list(APPEND LEDGER_APP_DEFS DEV_VERSION GIT_COMMIT="${_commit}")
    endif()
endif()

# Address book needs a larger buffer
if(ENABLE_ADDRESS_BOOK)
    set(LEDGER_SEPH_BUFFER_SIZE 448)
else()
    set(LEDGER_SEPH_BUFFER_SIZE 272)
endif()

#######################################################################
#                        ledger::target-profile                       #
#######################################################################
add_library(ledger_target_profile INTERFACE)
add_library(ledger::target-profile ALIAS ledger_target_profile)

target_compile_definitions(ledger_target_profile INTERFACE
    ${LEDGER_COMMON_DEFS}
    ${LEDGER_CRYPTO_DEFS}
    ${LEDGER_TARGET_DEFS}
    TARGET="${TARGET}"
    TARGET_NAME="${TARGET_NAME}"
    API_LEVEL=${LEDGER_API_LEVEL}
    APPNAME="${LEDGER_APPNAME}"
    APPVERSION="${LEDGER_APPVERSION}"
    ${LEDGER_APP_DEFS}
    SDK_NAME="ledger-secure-sdk"
    SDK_VERSION="${LEDGER_SDK_VERSION}"
    SDK_HASH="${LEDGER_SDK_HASH}"
    OS_IO_SEPH_BUFFER_SIZE=${LEDGER_SEPH_BUFFER_SIZE}
)

if(LEDGER_FEATURE_BLE)
    target_compile_definitions(ledger_target_profile INTERFACE
        HAVE_BLE BLE_COMMAND_TIMEOUT_MS=2000 HAVE_BLE_APDU)
endif()

if(LEDGER_FEATURE_NFC)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_NFC)
endif()

if(ENABLE_NFC_READER AND LEDGER_TARGET_HAS_NFC)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_NFC_READER)
endif()


if(ENABLE_ADDRESS_BOOK)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_ADDRESS_BOOK)
endif()

if(LEDGER_FEATURE_TX_CHECK)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_TX_CHECK)
    if(ENABLE_TX_CHECK_APDU)
        target_compile_definitions(ledger_target_profile INTERFACE HAVE_TX_CHECK_APDU)
    endif()
endif()

if(ENABLE_GATING)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_GATING)
    if(ENABLE_GATING_APDU)
        target_compile_definitions(ledger_target_profile INTERFACE HAVE_GATING_APDU)
    endif()
endif()

if(LEDGER_FEATURE_QRCODE)
    target_compile_definitions(ledger_target_profile INTERFACE NBGL_QRCODE)
endif()
if(ENABLE_NBGL_KEYBOARD)
    target_compile_definitions(ledger_target_profile INTERFACE NBGL_KEYBOARD)
endif()
if(ENABLE_NBGL_KEYPAD)
    target_compile_definitions(ledger_target_profile INTERFACE NBGL_KEYPAD)
endif()

if(ENABLE_SWAP OR ENABLE_TESTING_SWAP)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_SWAP)
endif()

if(ENABLE_APP_STORAGE)
    target_compile_definitions(ledger_target_profile INTERFACE
        HAVE_APP_STORAGE APP_STORAGE_SIZE=${APP_STORAGE_SIZE}
        HAVE_APP_STORAGE_PROP_SETTINGS=$<BOOL:${ENABLE_APP_STORAGE_PROP_SETTINGS}>
        HAVE_APP_STORAGE_PROP_DATA=$<BOOL:${ENABLE_APP_STORAGE_PROP_DATA}>)
endif()

if(DEBUG_OS_STACK_CONSUMPTION)
    target_compile_definitions(ledger_target_profile INTERFACE DEBUG_OS_STACK_CONSUMPTION=1)
endif()

if(MEMORY_PROFILING AND DEBUG)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_MEMORY_PROFILING)
endif()

if(ENABLE_APP_STACK_CANARY)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_BOLOS_APP_STACK_CANARY)
endif()


if(LEDGER_FEATURE_USB)
    target_compile_definitions(ledger_target_profile INTERFACE
        HAVE_IO_USB HAVE_L4_USBLIB IO_USB_MAX_ENDPOINTS=6 HAVE_USB_APDU
        USB_SEGMENT_SIZE=64)
endif()

if(ENABLE_USB_CCID)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_CCID_USB)
endif()

if(ENABLE_USB_HIDKBD)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_USB_HIDKBD)
endif()

if(ENABLE_RSA)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_RSA)
endif()

if(NOT DISABLE_STANDARD_WEBUSB)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_WEBUSB)
endif()

if(LEDGER_FEATURE_U2F)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_IO_U2F)
endif()

if(NOT DISABLE_STANDARD_SNPRINTF)
    target_compile_definitions(ledger_target_profile INTERFACE
        HAVE_SPRINTF HAVE_SNPRINTF_FORMAT_U HAVE_SNPRINTF_FORMAT_LL)
endif()

target_compile_definitions(ledger_target_profile INTERFACE IO_HID_EP_LENGTH=64)

if(NOT DISABLE_STANDARD_SEPROXYHAL)
    target_compile_definitions(ledger_target_profile INTERFACE OS_IO_SEPROXYHAL)
endif()

if(NOT DISABLE_STANDARD_APP_SYNC_RAPDU)
    target_compile_definitions(ledger_target_profile INTERFACE STANDARD_APP_SYNC_RAPDU)
endif()

if(NOT DISABLE_OS_IO_STACK_USE)
    target_compile_definitions(ledger_target_profile INTERFACE USE_OS_IO_STACK)
endif()

if(DEBUG_OVER_USB)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_PRINTF_CDC HAVE_CDCUSB)
endif()

if(DEBUG_SEMIHOSTED)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_SEMIHOSTED_PRINTF)
endif()

set(_option_defs "")
if(DEBUG OR DEBUG_OVER_USB OR DEBUG_SEMIHOSTED)
    target_compile_definitions(ledger_target_profile INTERFACE HAVE_PRINTF PRINTF=mcu_usb_printf)
    if(NOT DISABLE_DEBUG_LEDGER_ASSERT)
        target_compile_definitions(ledger_target_profile INTERFACE
            HAVE_LEDGER_ASSERT_DISPLAY LEDGER_ASSERT_CONFIG_FILE_INFO)
    endif()
    if(NOT DISABLE_DEBUG_THROW)
        target_compile_definitions(ledger_target_profile INTERFACE HAVE_DEBUG_THROWS)
    endif()
else()
    # Function-style macro: not supported by compile definitions.
    target_compile_options(ledger_target_profile INTERFACE "-DPRINTF(...)=")
    set(_option_defs "PRINTF(...)=")
endif()
# Defines passed as compile options, for the app defines list.
set(LEDGER_PROFILE_OPTION_DEFS "${_option_defs}" CACHE INTERNAL "")

get_target_property(_profile ledger_target_profile INTERFACE_COMPILE_DEFINITIONS)
string(REPLACE ";" "\n" _profile "${_profile}")
file(WRITE ${CMAKE_BINARY_DIR}/target_profile_defines.txt "${_profile}\n")
