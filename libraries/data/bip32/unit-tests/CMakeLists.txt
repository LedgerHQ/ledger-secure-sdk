project(unit_tests_lib_data_bip32 LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_bip32
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bip32/bip32.c
    INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)

ledger_unit_tests_add_test(
    NAME         test_bip32_path_pattern
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bip32/bip32_path_pattern.c
    INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
