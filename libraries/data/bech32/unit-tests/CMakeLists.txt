project(unit_tests_lib_data_bech32 LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_segwit_addr
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bech32/segwit_addr.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/bech32
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
