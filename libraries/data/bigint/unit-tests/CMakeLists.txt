project(unit_tests_lib_data_bigint LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_uint128
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bigint/uint128.c
                 ${LEDGER_SDK_ROOT}/libraries/data/bigint/uint_limbs.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/bigint
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)

ledger_unit_tests_add_test(
    NAME         test_uint256
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/bigint/uint256.c
                 ${LEDGER_SDK_ROOT}/libraries/data/bigint/uint128.c
                 ${LEDGER_SDK_ROOT}/libraries/data/bigint/uint_limbs.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/bigint
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
