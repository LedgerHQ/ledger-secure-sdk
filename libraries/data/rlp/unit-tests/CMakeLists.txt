project(unit_tests_lib_data_rlp LANGUAGES C)

# LedgerUT and ledger_unit_tests_init() live in the root CMakeLists.txt.

ledger_unit_tests_add_test(
    NAME         test_rlp_utils
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/rlp/rlp_utils.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/rlp
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)

ledger_unit_tests_add_test(
    NAME         test_rlp_item
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/rlp/rlp_item.c
                 ${LEDGER_SDK_ROOT}/libraries/data/rlp/rlp_utils.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/rlp
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)

ledger_unit_tests_add_test(
    NAME         test_rlp_encoder
    SOURCES      ${LEDGER_SDK_ROOT}/libraries/data/rlp/rlp_encoder.c
    INCLUDE_DIRS ${LEDGER_SDK_ROOT}/libraries/data/rlp
                 ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK}
)
