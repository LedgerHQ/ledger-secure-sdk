project(unit_tests_lib_data_bip44 LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_bip44_standard
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bip44/bip44_standard.c
                 ${LEDGER_SDK_ROOT}/libraries/data/bip32/bip32_path_pattern.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/bip44
                 ${LEDGER_SDK_ROOT}/libraries/data/bip32
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
