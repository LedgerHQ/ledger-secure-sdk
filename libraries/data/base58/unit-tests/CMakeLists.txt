project(unit_tests_lib_data_base58 LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_base58
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/base58/base58.c
    INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
