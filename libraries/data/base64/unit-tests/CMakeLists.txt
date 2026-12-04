project(unit_tests_lib_data_base64 LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_base64
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/base64/base64.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/base64
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
