project(unit_tests_gating LANGUAGES C)

# gating.c uses cx_sha256_init_no_throw, cx_hash_update/final, is_printable_string and
# check_signature_with_pki: all mocked
ledger_unit_tests_add_test(
    NAME            test_gating
    SOURCES         ${LEDGER_SDK_ROOT}/lib_tlv/tlv_library.c
                    ${LEDGER_SDK_ROOT}/app_features/common/src/apdu_chunks.c
                    ${LEDGER_SDK_ROOT}/app_features/gating/src/gating.c
                    ${LEDGER_SDK_ROOT}/lib_tlv/unit-tests/test_utils.c
    MOCK_HEADERS    ${LEDGER_SDK_ROOT}/lib_cxng/include/lcx_sha256.h
                    ${LEDGER_SDK_ROOT}/lib_cxng/include/lcx_hash.h
                    ${LEDGER_SDK_ROOT}/include/os_utils.h
                    ${LEDGER_SDK_ROOT}/lib_pki/ledger_pki.h
    INCLUDE_DIRS    ${CMAKE_CURRENT_SOURCE_DIR}
                    ${LEDGER_SDK_ROOT}/lib_tlv/unit-tests
                    ${LEDGER_SDK_ROOT}/app_features/common/include
                    ${LEDGER_SDK_ROOT}/app_features/gating/include
                    ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS    ${UT_COMPILE_DEFS_SDK}
                    HAVE_GATING
                    HAVE_GATING_APDU
                    APPNAME="UnitTests"
                    WITH_STDIO
    COMPILE_OPTIONS -Wno-comment
                    -UHAVE_ADDRESS_BOOK
                    -UHAVE_TX_CHECK
)
