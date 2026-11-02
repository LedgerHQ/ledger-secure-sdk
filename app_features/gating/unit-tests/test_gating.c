/*****************************************************************************
 *   (c) 2026 Ledger SAS.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *
 *****************************************************************************/

/**
 * @file test_gating.c
 * @brief Unit tests for gating.c: APDU reception, descriptor checks and prelude display.
 *
 * The app callbacks of gating_entrypoints.h are implemented here and driven by the tests.
 * Hashing and the PKI signature check are mocked.
 */

#include <ctype.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "unity.h"
#include "Mocklcx_sha256.h"
#include "Mocklcx_hash.h"
#include "Mockos_utils.h"
#include "Mockledger_pki.h"

#include "apdu_chunks.h"
#include "gating.h"
#include "gating_entrypoints.h"
#include "os_pki.h"
#include "status_words.h"
#include "test_utils.h"

const nbgl_icon_details_t C_Ledger_64px = {0};

#define TAG_STRUCTURE_TYPE    0x01
#define TAG_STRUCTURE_VERSION 0x02
#define TAG_ADDRESS           0x22
#define TAG_CHAIN_ID          0x23
#define TAG_DOMAIN_HASH       0x28
#define TAG_PRIMARY_TYPE_HASH 0x2A
#define TAG_SELECTOR          0x40
#define TAG_INTRO_MSG         0x82
#define TAG_TINY_URL          0x83
#define TAG_TX_TYPE           0x84
#define TAG_DER_SIGNATURE     0x15

#define TYPE_GATED_SIGNING 0x0D
#define VERSION_1          0x01

#define P1_PROVIDE 0x01

#define INTRO_MSG "Use a safer signing flow."
#define TINY_URL  "ledger.com/safer"

#define SIGNATURE_LEN 70

static const uint8_t ADDRESS[20] = {
    0x6b, 0x17, 0x54, 0x74, 0xe8, 0x90, 0x94, 0xc4, 0x4d, 0xa9,
    0x8b, 0x95, 0x4e, 0xed, 0xea, 0xc4, 0x95, 0x27, 0x1d, 0x0f,
};
static const uint8_t SELECTOR[4] = {0x70, 0xa0, 0x82, 0x31};

/* ── App callbacks ───────────────────────────────────────────────────────── */

static bool                s_reception_allowed;
static bool                s_descriptor_accepted;
static bool                s_transaction_matches;
static uint8_t             s_counter;
static int                 s_counter_writes;
static int                 s_check_descriptor_calls;
static gating_descriptor_t s_last_descriptor;
static const void         *s_last_app_data;
static int                 s_check_transaction_calls;

static const uint8_t          APP_DATA = 0x5A;
static const gating_context_t TX_CTX = {.type = GATING_TX_TYPE_TRANSACTION, .app_data = &APP_DATA};

bool handle_gating_reception_allowed(void)
{
    return s_reception_allowed;
}

bool handle_check_gating_descriptor(const gating_descriptor_t *descriptor)
{
    s_check_descriptor_calls++;
    memcpy(&s_last_descriptor, descriptor, sizeof(s_last_descriptor));
    return s_descriptor_accepted;
}

bool handle_check_gating_transaction(const gating_descriptor_t *descriptor, const void *app_data)
{
    (void) descriptor;
    s_check_transaction_calls++;
    s_last_app_data = app_data;
    return s_transaction_matches;
}

uint8_t handle_gating_get_counter(void)
{
    return s_counter;
}

void handle_gating_set_counter(uint8_t counter)
{
    s_counter = counter;
    s_counter_writes++;
}

/* ── Helpers ─────────────────────────────────────────────────────────────── */

typedef struct {
    bool        with_type;
    uint8_t     type;
    bool        with_version;
    uint8_t     version;
    const void *address;
    size_t      address_len;
    bool        with_chain_id;
    const void *selector;
    size_t      selector_len;
    const char *intro_msg;
    const char *tiny_url;
    bool        with_tx_type;
    uint8_t     tx_type;
    bool        with_signature;
    size_t      domain_hash_len;
    size_t      primary_type_hash_len;
} descriptor_params_t;

static descriptor_params_t valid_params(void)
{
    descriptor_params_t params = {
        .with_type      = true,
        .type           = TYPE_GATED_SIGNING,
        .with_version   = true,
        .version        = VERSION_1,
        .address        = ADDRESS,
        .address_len    = sizeof(ADDRESS),
        .with_chain_id  = true,
        .selector       = SELECTOR,
        .selector_len   = sizeof(SELECTOR),
        .intro_msg      = INTRO_MSG,
        .tiny_url       = TINY_URL,
        .with_tx_type   = true,
        .tx_type        = GATING_TX_TYPE_TRANSACTION,
        .with_signature = true,
    };
    return params;
}

static size_t build_descriptor(uint8_t *payload, const descriptor_params_t *params)
{
    size_t  offset = 0;
    uint8_t signature[SIGNATURE_LEN];
    uint8_t hash[GATING_HASH_SIZE + 1];

    if (params->with_type) {
        append_tlv_uint8(payload, &offset, TAG_STRUCTURE_TYPE, params->type);
    }
    if (params->with_version) {
        append_tlv_uint8(payload, &offset, TAG_STRUCTURE_VERSION, params->version);
    }
    if (params->with_tx_type) {
        append_tlv_uint8(payload, &offset, TAG_TX_TYPE, params->tx_type);
    }
    if (params->address != NULL) {
        append_tlv(payload, &offset, TAG_ADDRESS, params->address, params->address_len);
    }
    if (params->with_chain_id) {
        append_tlv_uint64(payload, &offset, TAG_CHAIN_ID, 1);
    }
    if (params->domain_hash_len != 0) {
        memset(hash, 0xD0, sizeof(hash));
        append_tlv(payload, &offset, TAG_DOMAIN_HASH, hash, params->domain_hash_len);
    }
    if (params->primary_type_hash_len != 0) {
        memset(hash, 0x7E, sizeof(hash));
        append_tlv(payload, &offset, TAG_PRIMARY_TYPE_HASH, hash, params->primary_type_hash_len);
    }
    if (params->intro_msg != NULL) {
        append_tlv_string(payload, &offset, TAG_INTRO_MSG, params->intro_msg);
    }
    if (params->tiny_url != NULL) {
        append_tlv_string(payload, &offset, TAG_TINY_URL, params->tiny_url);
    }
    if (params->selector != NULL) {
        append_tlv(payload, &offset, TAG_SELECTOR, params->selector, params->selector_len);
    }
    if (params->with_signature) {
        memset(signature, 0x42, sizeof(signature));
        append_tlv(payload, &offset, TAG_DER_SIGNATURE, signature, sizeof(signature));
    }
    return offset;
}

/* Send a TLV payload in a single chunk, prefixed by its length. */
static bolos_err_t send_payload(const uint8_t *payload, size_t payload_len)
{
    uint8_t apdu[512];

    apdu[0] = (payload_len >> 8) & 0xFF;
    apdu[1] = payload_len & 0xFF;
    memcpy(apdu + 2, payload, payload_len);
    return gating_handle_apdu(apdu, payload_len + 2, P1_PROVIDE, APDU_CHUNKS_P2_FIRST);
}

static bolos_err_t send_descriptor(const descriptor_params_t *params)
{
    uint8_t payload[512];
    size_t  len = build_descriptor(payload, params);

    return send_payload(payload, len);
}

static bolos_err_t send_valid_descriptor(void)
{
    descriptor_params_t params = valid_params();

    return send_descriptor(&params);
}

static bool is_printable_string_stub(const char *str, size_t len, int n)
{
    (void) n;
    for (size_t i = 0; i < len; i++) {
        if (!isprint((unsigned char) str[i])) {
            return false;
        }
    }
    return true;
}

static nbgl_warning_t s_warning;

void setUp(void)
{
    Mocklcx_sha256_Init();
    Mocklcx_hash_Init();
    Mockos_utils_Init();
    Mockledger_pki_Init();

    cx_sha256_init_no_throw_IgnoreAndReturn(CX_OK);
    cx_hash_update_IgnoreAndReturn(CX_OK);
    cx_hash_final_IgnoreAndReturn(CX_OK);
    is_printable_string_Stub(is_printable_string_stub);
    check_signature_with_pki_IgnoreAndReturn(CHECK_SIGNATURE_WITH_PKI_SUCCESS);

    s_reception_allowed      = true;
    s_descriptor_accepted    = true;
    s_transaction_matches    = true;
    s_counter                = 0;
    s_counter_writes         = 0;
    s_check_descriptor_calls = 0;
    memset(&s_last_descriptor, 0, sizeof(s_last_descriptor));
    s_last_app_data           = NULL;
    s_check_transaction_calls = 0;
    gating_clear();
    memset(&s_warning, 0, sizeof(s_warning));
}

void tearDown(void)
{
    Mocklcx_sha256_Verify();
    Mocklcx_sha256_Destroy();
    Mocklcx_hash_Verify();
    Mocklcx_hash_Destroy();
    Mockos_utils_Verify();
    Mockos_utils_Destroy();
    Mockledger_pki_Verify();
    Mockledger_pki_Destroy();
}

/* ── Reception ───────────────────────────────────────────────────────────── */

static void test_valid_descriptor(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_is_received());
    TEST_ASSERT_EQUAL_INT(1, s_check_descriptor_calls);
    TEST_ASSERT_EQUAL_INT(GATING_TX_TYPE_TRANSACTION, s_last_descriptor.tx_type);
    TEST_ASSERT_EQUAL_UINT8(sizeof(ADDRESS), s_last_descriptor.address_len);
    TEST_ASSERT_EQUAL_MEMORY(ADDRESS, s_last_descriptor.address, sizeof(ADDRESS));
    TEST_ASSERT_EQUAL_UINT8(sizeof(SELECTOR), s_last_descriptor.selector_len);
    TEST_ASSERT_EQUAL_MEMORY(SELECTOR, s_last_descriptor.selector, sizeof(SELECTOR));
    TEST_ASSERT_TRUE(s_last_descriptor.chain_id_received);
    TEST_ASSERT_EQUAL_UINT64(1, s_last_descriptor.chain_id);
    TEST_ASSERT_EQUAL_STRING(INTRO_MSG, s_last_descriptor.intro_msg);
    TEST_ASSERT_EQUAL_STRING(TINY_URL, s_last_descriptor.tiny_url);
    TEST_ASSERT_FALSE(s_last_descriptor.domain_hash_received);
    TEST_ASSERT_FALSE(s_last_descriptor.primary_type_hash_received);
}

static void test_structured_message_descriptor(void)
{
    uint8_t             expected[GATING_HASH_SIZE];
    descriptor_params_t params = valid_params();

    params.tx_type               = GATING_TX_TYPE_MESSAGE;
    params.address               = NULL;
    params.with_chain_id         = false;
    params.selector              = NULL;
    params.domain_hash_len       = GATING_HASH_SIZE;
    params.primary_type_hash_len = GATING_HASH_SIZE;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_descriptor(&params));
    TEST_ASSERT_EQUAL_UINT8(0, s_last_descriptor.address_len);
    TEST_ASSERT_TRUE(s_last_descriptor.domain_hash_received);
    TEST_ASSERT_TRUE(s_last_descriptor.primary_type_hash_received);
    memset(expected, 0xD0, sizeof(expected));
    TEST_ASSERT_EQUAL_MEMORY(expected, s_last_descriptor.domain_hash, sizeof(expected));
    memset(expected, 0x7E, sizeof(expected));
    TEST_ASSERT_EQUAL_MEMORY(expected, s_last_descriptor.primary_type_hash, sizeof(expected));
}

static void test_structured_message_hash_sizes(void)
{
    descriptor_params_t params;

    params                 = valid_params();
    params.domain_hash_len = GATING_HASH_SIZE - 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params                 = valid_params();
    params.domain_hash_len = GATING_HASH_SIZE + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params                       = valid_params();
    params.primary_type_hash_len = GATING_HASH_SIZE - 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    TEST_ASSERT_EQUAL_INT(0, s_check_descriptor_calls);
}

static void test_optional_fields_absent(void)
{
    descriptor_params_t params = valid_params();

    params.with_chain_id = false;
    params.selector      = NULL;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_descriptor(&params));
    TEST_ASSERT_FALSE(s_last_descriptor.chain_id_received);
    TEST_ASSERT_EQUAL_UINT8(0, s_last_descriptor.selector_len);
}

static void test_address_max_size(void)
{
    uint8_t             address[GATING_ADDRESS_MAX_SIZE];
    descriptor_params_t params = valid_params();

    memset(address, 0xA5, sizeof(address));
    params.address     = address;
    params.address_len = sizeof(address);
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_descriptor(&params));
    TEST_ASSERT_EQUAL_UINT8(GATING_ADDRESS_MAX_SIZE, s_last_descriptor.address_len);
}

static void test_two_chunks(void)
{
    uint8_t             payload[512];
    uint8_t             apdu[512];
    descriptor_params_t params = valid_params();
    size_t              len    = build_descriptor(payload, &params);
    size_t              split  = 40;

    apdu[0] = (len >> 8) & 0xFF;
    apdu[1] = len & 0xFF;
    memcpy(apdu + 2, payload, split);
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS,
                            gating_handle_apdu(apdu, split + 2, P1_PROVIDE, APDU_CHUNKS_P2_FIRST));
    TEST_ASSERT_FALSE(gating_is_received());

    memcpy(apdu, payload + split, len - split);
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS,
                            gating_handle_apdu(apdu, len - split, P1_PROVIDE, APDU_CHUNKS_P2_NEXT));
    TEST_ASSERT_TRUE(gating_is_received());
}

static void test_wrong_p2(void)
{
    uint8_t apdu[] = {0x00, 0x01, 0x00};

    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA,
                            gating_handle_apdu(apdu, sizeof(apdu), P1_PROVIDE, 0x01));
}

static void test_unknown_p1(void)
{
    uint8_t apdu[] = {0x00, 0x01, 0x00};

    TEST_ASSERT_EQUAL_HEX16(SWO_WRONG_P1_P2,
                            gating_handle_apdu(apdu, sizeof(apdu), 0xFF, APDU_CHUNKS_P2_FIRST));
    TEST_ASSERT_FALSE(gating_is_received());
}

static void test_unknown_p1_keeps_pending_upload(void)
{
    uint8_t             payload[512];
    uint8_t             apdu[512];
    descriptor_params_t params = valid_params();
    size_t              len    = build_descriptor(payload, &params);
    size_t              split  = 40;

    apdu[0] = (len >> 8) & 0xFF;
    apdu[1] = len & 0xFF;
    memcpy(apdu + 2, payload, split);
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS,
                            gating_handle_apdu(apdu, split + 2, P1_PROVIDE, APDU_CHUNKS_P2_FIRST));

    // An incomplete first chunk with an unknown P1 is refused before reassembly
    uint8_t other[] = {0x00, 0x10, 0x00};
    TEST_ASSERT_EQUAL_HEX16(SWO_WRONG_P1_P2,
                            gating_handle_apdu(other, sizeof(other), 0xFF, APDU_CHUNKS_P2_FIRST));

    memcpy(apdu, payload + split, len - split);
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS,
                            gating_handle_apdu(apdu, len - split, P1_PROVIDE, APDU_CHUNKS_P2_NEXT));
    TEST_ASSERT_TRUE(gating_is_received());
}

static void test_continuation_without_first(void)
{
    uint8_t apdu[] = {0x01, 0x02};

    TEST_ASSERT_EQUAL_HEX16(
        SWO_INCORRECT_DATA,
        gating_handle_apdu(apdu, sizeof(apdu), P1_PROVIDE, APDU_CHUNKS_P2_NEXT));
}

static void test_payload_too_large(void)
{
    uint8_t apdu[] = {0xFF, 0xFF, 0x00};

    TEST_ASSERT_EQUAL_HEX16(
        SWO_INCORRECT_DATA,
        gating_handle_apdu(apdu, sizeof(apdu), P1_PROVIDE, APDU_CHUNKS_P2_FIRST));
}

static void test_continuation_from_another_feature(void)
{
    uint8_t  apdu[] = {0x00, 0x10, 0x01};
    uint8_t  next[] = {0x02};
    uint8_t *out    = NULL;
    size_t   len    = 0;

    TEST_ASSERT_EQUAL_HEX16(
        SWO_SUCCESS, gating_handle_apdu(apdu, sizeof(apdu), P1_PROVIDE, APDU_CHUNKS_P2_FIRST));
    TEST_ASSERT_EQUAL_INT(
        APDU_CHUNKS_ERROR,
        apdu_chunks_reassemble(0x10, next, sizeof(next), APDU_CHUNKS_P2_NEXT, &out, &len));
    // The pending reassembly is dropped
    TEST_ASSERT_EQUAL_HEX16(
        SWO_INCORRECT_DATA,
        gating_handle_apdu(next, sizeof(next), P1_PROVIDE, APDU_CHUNKS_P2_NEXT));
}

static void test_missing_mandatory_tags(void)
{
    descriptor_params_t params;

    params           = valid_params();
    params.with_type = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params              = valid_params();
    params.with_version = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params              = valid_params();
    params.with_tx_type = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params           = valid_params();
    params.intro_msg = NULL;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params          = valid_params();
    params.tiny_url = NULL;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params                = valid_params();
    params.with_signature = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    TEST_ASSERT_FALSE(gating_is_received());
    TEST_ASSERT_EQUAL_INT(0, s_check_descriptor_calls);
}

static void test_wrong_type_or_version(void)
{
    descriptor_params_t params;

    params      = valid_params();
    params.type = TYPE_GATED_SIGNING + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params         = valid_params();
    params.version = VERSION_1 + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params         = valid_params();
    params.tx_type = GATING_TX_TYPE_COUNT;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));
}

static void test_field_sizes(void)
{
    uint8_t             big[GATING_ADDRESS_MAX_SIZE + GATING_SELECTOR_MAX_SIZE + 1] = {0};
    char                long_url[GATING_TINY_URL_MAX_SIZE + 2];
    descriptor_params_t params;

    params             = valid_params();
    params.address_len = GATING_ADDRESS_MIN_SIZE - 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params             = valid_params();
    params.address     = big;
    params.address_len = GATING_ADDRESS_MAX_SIZE + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params              = valid_params();
    params.selector     = big;
    params.selector_len = GATING_SELECTOR_MAX_SIZE + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    memset(long_url, 'a', sizeof(long_url) - 1);
    long_url[sizeof(long_url) - 1] = '\0';
    params                         = valid_params();
    params.tiny_url                = long_url;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));
}

static void test_invalid_strings(void)
{
    descriptor_params_t params;

    params           = valid_params();
    params.intro_msg = "";
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));

    params          = valid_params();
    params.tiny_url = "ledger.com/\x01";
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));
}

static void test_bad_signature(void)
{
    check_signature_with_pki_StopIgnore();
    check_signature_with_pki_IgnoreAndReturn(CHECK_SIGNATURE_WITH_PKI_WRONG_SIGNATURE);
    TEST_ASSERT_EQUAL_HEX16(SWO_SECURITY_CONDITION_NOT_SATISFIED, send_valid_descriptor());
    TEST_ASSERT_FALSE(gating_is_received());
    TEST_ASSERT_EQUAL_INT(0, s_check_descriptor_calls);
}

/* ── Signed content ──────────────────────────────────────────────────────── */

static uint8_t       s_hashed[512];
static size_t        s_hashed_len;
static uint8_t       s_pki_hash[CX_SHA256_SIZE];
static size_t        s_pki_hash_len;
static uint8_t       s_pki_key_usage;
static cx_curve_t    s_pki_curve;
static uint8_t       s_pki_signature[SIGNATURE_LEN];
static size_t        s_pki_signature_len;
static const uint8_t DIGEST_BYTE = 0xD1;

static cx_err_t hash_update_stub(cx_hash_t *hash, const uint8_t *in, size_t in_len, int n)
{
    (void) hash;
    (void) n;
    TEST_ASSERT_TRUE(s_hashed_len + in_len <= sizeof(s_hashed));
    memcpy(s_hashed + s_hashed_len, in, in_len);
    s_hashed_len += in_len;
    return CX_OK;
}

static cx_err_t hash_final_stub(cx_hash_t *hash, uint8_t *digest, int n)
{
    (void) hash;
    (void) n;
    memset(digest, DIGEST_BYTE, CX_SHA256_SIZE);
    return CX_OK;
}

static check_signature_with_pki_status_t pki_stub(const buffer_t    hash,
                                                  const uint8_t    *expected_key_usage,
                                                  const cx_curve_t *expected_curve,
                                                  const buffer_t    signature,
                                                  int               n)
{
    (void) n;
    TEST_ASSERT_TRUE(hash.size <= sizeof(s_pki_hash));
    TEST_ASSERT_TRUE(signature.size <= sizeof(s_pki_signature));
    memcpy(s_pki_hash, hash.ptr, hash.size);
    s_pki_hash_len  = hash.size;
    s_pki_key_usage = *expected_key_usage;
    s_pki_curve     = *expected_curve;
    memcpy(s_pki_signature, signature.ptr, signature.size);
    s_pki_signature_len = signature.size;
    return CHECK_SIGNATURE_WITH_PKI_SUCCESS;
}

static void record_signed_content(void)
{
    s_hashed_len        = 0;
    s_pki_hash_len      = 0;
    s_pki_signature_len = 0;
    cx_hash_update_StopIgnore();
    cx_hash_update_Stub(hash_update_stub);
    cx_hash_final_StopIgnore();
    cx_hash_final_Stub(hash_final_stub);
    check_signature_with_pki_StopIgnore();
    check_signature_with_pki_Stub(pki_stub);
}

static void assert_pki_request(void)
{
    uint8_t digest[CX_SHA256_SIZE];
    uint8_t signature[SIGNATURE_LEN];

    memset(digest, DIGEST_BYTE, sizeof(digest));
    memset(signature, 0x42, sizeof(signature));
    TEST_ASSERT_EQUAL_size_t(CX_SHA256_SIZE, s_pki_hash_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(digest, s_pki_hash, CX_SHA256_SIZE);
    TEST_ASSERT_EQUAL_HEX8(CERTIFICATE_PUBLIC_KEY_USAGE_GATED_SIGNING, s_pki_key_usage);
    TEST_ASSERT_EQUAL_INT(CX_CURVE_SECP256K1, s_pki_curve);
    TEST_ASSERT_EQUAL_size_t(SIGNATURE_LEN, s_pki_signature_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(signature, s_pki_signature, SIGNATURE_LEN);
}

static void test_signed_content(void)
{
    uint8_t             signed_fields[512];
    descriptor_params_t params = valid_params();
    size_t              len;

    params.with_signature = false;
    len                   = build_descriptor(signed_fields, &params);

    record_signed_content();
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    // Every raw TLV but the signature, in reception order
    TEST_ASSERT_EQUAL_size_t(len, s_hashed_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(signed_fields, s_hashed, len);
    assert_pki_request();
}

static void test_signed_content_signature_first(void)
{
    uint8_t             signed_fields[512];
    uint8_t             payload[512];
    uint8_t             signature[SIGNATURE_LEN];
    descriptor_params_t params = valid_params();
    size_t              len;
    size_t              offset = 0;

    params.with_signature = false;
    len                   = build_descriptor(signed_fields, &params);
    memset(signature, 0x42, sizeof(signature));
    append_tlv(payload, &offset, TAG_DER_SIGNATURE, signature, sizeof(signature));
    memcpy(payload + offset, signed_fields, len);

    record_signed_content();
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_payload(payload, offset + len));
    TEST_ASSERT_EQUAL_size_t(len, s_hashed_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(signed_fields, s_hashed, len);
    assert_pki_request();
}

static void test_rejected_by_app(void)
{
    s_descriptor_accepted = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_valid_descriptor());
    TEST_ASSERT_FALSE(gating_is_received());
}

static void test_reception_not_allowed(void)
{
    s_reception_allowed = false;
    TEST_ASSERT_EQUAL_HEX16(SWO_COMMAND_NOT_ALLOWED, send_valid_descriptor());
    TEST_ASSERT_FALSE(gating_is_received());
}

static void test_provide_descriptor_status(void)
{
    uint8_t             payload[512];
    descriptor_params_t params = valid_params();
    buffer_t            buf    = {.ptr = payload, .size = build_descriptor(payload, &params)};

    TEST_ASSERT_EQUAL_INT(GATING_SUCCESS, gating_provide_descriptor(&buf));

    gating_clear();
    s_reception_allowed = false;
    TEST_ASSERT_EQUAL_INT(GATING_NOT_ALLOWED, gating_provide_descriptor(&buf));

    s_reception_allowed   = true;
    s_descriptor_accepted = false;
    TEST_ASSERT_EQUAL_INT(GATING_INVALID_DESCRIPTOR, gating_provide_descriptor(&buf));

    s_descriptor_accepted = true;
    check_signature_with_pki_StopIgnore();
    check_signature_with_pki_IgnoreAndReturn(CHECK_SIGNATURE_WITH_PKI_WRONG_SIGNATURE);
    TEST_ASSERT_EQUAL_INT(GATING_INVALID_SIGNATURE, gating_provide_descriptor(&buf));
    TEST_ASSERT_FALSE(gating_is_received());
}

static void test_status_to_sw(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, gating_status_to_sw(GATING_SUCCESS));
    TEST_ASSERT_EQUAL_HEX16(SWO_COMMAND_NOT_ALLOWED, gating_status_to_sw(GATING_NOT_ALLOWED));
    TEST_ASSERT_EQUAL_HEX16(SWO_SECURITY_CONDITION_NOT_SATISFIED,
                            gating_status_to_sw(GATING_INVALID_SIGNATURE));
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, gating_status_to_sw(GATING_INVALID_DESCRIPTOR));
}

static void test_failed_descriptor_drops_previous(void)
{
    descriptor_params_t params = valid_params();

    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    params.version = VERSION_1 + 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_INCORRECT_DATA, send_descriptor(&params));
    TEST_ASSERT_FALSE(gating_is_received());
}

/* ── Prelude ─────────────────────────────────────────────────────────────── */

static void test_apply_without_descriptor(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_TRUE(gating_apply_warning(&warning, &TX_CTX));
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_EQUAL_UINT8(0, s_counter);
}

static void test_apply_mismatch(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    s_transaction_matches = false;
    TEST_ASSERT_FALSE(gating_apply_warning(&warning, &TX_CTX));
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_EQUAL_UINT8(0, s_counter);
}

static void test_apply_displays_prelude(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_NOT_NULL(s_warning.prelude);
    TEST_ASSERT_EQUAL_STRING(INTRO_MSG, s_warning.prelude->description);
    TEST_ASSERT_NOT_NULL(s_warning.prelude->details);
    TEST_ASSERT_EQUAL_INT(QRCODE_WARNING, s_warning.prelude->details->type);
    TEST_ASSERT_EQUAL_STRING("https://" TINY_URL, s_warning.prelude->details->qrCode.url);
    TEST_ASSERT_EQUAL_STRING(TINY_URL, s_warning.prelude->details->qrCode.text1);
    TEST_ASSERT_BITS_HIGH(1 << GATED_SIGNING_WARN, s_warning.predefinedSet);
}

static void test_apply_url_with_scheme(void)
{
    descriptor_params_t params = valid_params();

    params.tiny_url = "http://ledger.com/safer";
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_descriptor(&params));
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_EQUAL_STRING("http://ledger.com/safer", s_warning.prelude->details->qrCode.url);
}

static void test_apply_period(void)
{
    for (uint8_t i = 1; i < GATING_DISPLAY_PERIOD; i++) {
        s_counter = i;
        memset(&s_warning, 0, sizeof(s_warning));
        TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
        TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
        TEST_ASSERT_NULL(s_warning.prelude);
        gating_on_approval();
        TEST_ASSERT_EQUAL_UINT8(i + 1, s_counter);
        gating_clear();
    }
    s_counter = GATING_DISPLAY_PERIOD;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_NOT_NULL(s_warning.prelude);
}

static void test_apply_counter_wrap(void)
{
    s_counter = GATING_DISPLAY_PERIOD;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_NOT_NULL(s_warning.prelude);
    gating_on_approval();
    TEST_ASSERT_EQUAL_UINT8(1, s_counter);
}

static void test_apply_counter_out_of_period(void)
{
    nbgl_warning_t warning = {0};

    // 0xFF % GATING_DISPLAY_PERIOD == 5
    s_counter = 0xFF;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&warning, &TX_CTX));
    TEST_ASSERT_NULL(warning.prelude);
    gating_on_approval();
    TEST_ASSERT_EQUAL_UINT8(6, s_counter);
}

static void test_apply_forwards_app_data(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_EQUAL_INT(1, s_check_transaction_calls);
    TEST_ASSERT_EQUAL_PTR(&APP_DATA, s_last_app_data);
}

static void test_apply_type_mismatch(void)
{
    nbgl_warning_t         warning = {0};
    const gating_context_t ctx     = {.type = GATING_TX_TYPE_MESSAGE, .app_data = NULL};

    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_FALSE(gating_apply_warning(&warning, &ctx));
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_EQUAL_INT(0, s_check_transaction_calls);
}

static void test_apply_without_context(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_FALSE(gating_apply_warning(&warning, NULL));
    TEST_ASSERT_EQUAL_INT(0, s_check_transaction_calls);
}

static void test_apply_clears_previous_prelude(void)
{
    nbgl_preludeDetails_t stale   = {0};
    nbgl_warning_t        warning = {.prelude = &stale};

    TEST_ASSERT_TRUE(gating_apply_warning(&warning, &TX_CTX));
    TEST_ASSERT_NULL(warning.prelude);
}

static void test_bind_then_set_prelude(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_bind(&TX_CTX));
    TEST_ASSERT_EQUAL_INT(1, s_check_transaction_calls);
    TEST_ASSERT_EQUAL_HEX16(SWO_COMMAND_NOT_ALLOWED, send_valid_descriptor());

    gating_set_prelude(&s_warning);
    TEST_ASSERT_BITS_HIGH(1 << GATED_SIGNING_WARN, s_warning.predefinedSet);
    TEST_ASSERT_NOT_NULL(s_warning.prelude);
    TEST_ASSERT_EQUAL_STRING(INTRO_MSG, s_warning.prelude->description);
    TEST_ASSERT_EQUAL_INT(1, s_check_transaction_calls);
    gating_on_approval();
    TEST_ASSERT_EQUAL_UINT8(1, s_counter);
}

static void test_set_prelude_detaches_previous_warning(void)
{
    static nbgl_warning_t        next_warning;
    static nbgl_preludeDetails_t app_prelude;

    memset(&next_warning, 0, sizeof(next_warning));
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_NOT_NULL(s_warning.prelude);

    gating_set_prelude(&next_warning);
    TEST_ASSERT_NULL(s_warning.prelude);
    TEST_ASSERT_NOT_NULL(next_warning.prelude);

    next_warning.prelude = &app_prelude;
    gating_clear();
    TEST_ASSERT_EQUAL_PTR(&app_prelude, next_warning.prelude);
}

static void test_bind_mismatch(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    s_transaction_matches = false;
    TEST_ASSERT_FALSE(gating_bind(&TX_CTX));
    // Not bound: a new descriptor is accepted
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    gating_on_approval();
    TEST_ASSERT_EQUAL_INT(0, s_counter_writes);
}

static void test_set_prelude_without_descriptor(void)
{
    nbgl_preludeDetails_t stale   = {0};
    nbgl_warning_t        warning = {.prelude = &stale, .predefinedSet = 1 << BLIND_SIGNING_WARN};

    TEST_ASSERT_TRUE(gating_bind(&TX_CTX));
    gating_set_prelude(&warning);
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_EQUAL_HEX32((1 << BLIND_SIGNING_WARN) | (1 << GATED_SIGNING_WARN),
                            warning.predefinedSet);
}

static void test_set_prelude_without_bind(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    gating_set_prelude(&warning);
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_BITS_HIGH(1 << GATED_SIGNING_WARN, warning.predefinedSet);
    TEST_ASSERT_EQUAL_INT(0, s_check_transaction_calls);
}

static void test_set_prelude_out_of_period(void)
{
    nbgl_warning_t warning = {0};

    s_counter = 1;
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_bind(&TX_CTX));
    gating_set_prelude(&warning);
    TEST_ASSERT_NULL(warning.prelude);
    TEST_ASSERT_BITS_HIGH(1 << GATED_SIGNING_WARN, warning.predefinedSet);
}

static void test_counter_written_once_on_confirm(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_EQUAL_INT(0, s_counter_writes);
    gating_on_approval();
    gating_on_approval();
    TEST_ASSERT_EQUAL_INT(1, s_counter_writes);
    TEST_ASSERT_EQUAL_UINT8(1, s_counter);
}

static void test_counter_unchanged_without_confirm(void)
{
    for (int i = 0; i < 3; i++) {
        memset(&s_warning, 0, sizeof(s_warning));
        TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
        TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
        // Displayed again since no signature was approved
        TEST_ASSERT_NOT_NULL(s_warning.prelude);
        gating_clear();
        TEST_ASSERT_NULL(s_warning.prelude);
        TEST_ASSERT_BITS_HIGH(1 << GATED_SIGNING_WARN, s_warning.predefinedSet);
        gating_on_approval();
    }
    TEST_ASSERT_EQUAL_INT(0, s_counter_writes);
    TEST_ASSERT_EQUAL_UINT8(0, s_counter);
}

static void test_confirm_without_descriptor(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_TRUE(gating_apply_warning(&warning, &TX_CTX));
    gating_on_approval();
    TEST_ASSERT_EQUAL_INT(0, s_counter_writes);
}

static void test_descriptor_locked_while_in_use(void)
{
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
    TEST_ASSERT_TRUE(gating_apply_warning(&s_warning, &TX_CTX));
    TEST_ASSERT_EQUAL_HEX16(SWO_COMMAND_NOT_ALLOWED, send_valid_descriptor());
    TEST_ASSERT_EQUAL_STRING(INTRO_MSG, s_warning.prelude->description);
    // A second review cannot reuse the descriptor
    TEST_ASSERT_FALSE(gating_apply_warning(&s_warning, &TX_CTX));

    gating_clear();
    TEST_ASSERT_FALSE(gating_is_received());
    TEST_ASSERT_EQUAL_HEX16(SWO_SUCCESS, send_valid_descriptor());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_valid_descriptor);
    RUN_TEST(test_optional_fields_absent);
    RUN_TEST(test_structured_message_descriptor);
    RUN_TEST(test_structured_message_hash_sizes);
    RUN_TEST(test_address_max_size);
    RUN_TEST(test_two_chunks);
    RUN_TEST(test_wrong_p2);
    RUN_TEST(test_unknown_p1);
    RUN_TEST(test_unknown_p1_keeps_pending_upload);
    RUN_TEST(test_continuation_without_first);
    RUN_TEST(test_payload_too_large);
    RUN_TEST(test_continuation_from_another_feature);
    RUN_TEST(test_missing_mandatory_tags);
    RUN_TEST(test_wrong_type_or_version);
    RUN_TEST(test_field_sizes);
    RUN_TEST(test_invalid_strings);
    RUN_TEST(test_bad_signature);
    RUN_TEST(test_signed_content);
    RUN_TEST(test_signed_content_signature_first);
    RUN_TEST(test_rejected_by_app);
    RUN_TEST(test_reception_not_allowed);
    RUN_TEST(test_provide_descriptor_status);
    RUN_TEST(test_status_to_sw);
    RUN_TEST(test_failed_descriptor_drops_previous);
    RUN_TEST(test_apply_without_descriptor);
    RUN_TEST(test_apply_mismatch);
    RUN_TEST(test_apply_displays_prelude);
    RUN_TEST(test_apply_url_with_scheme);
    RUN_TEST(test_apply_period);
    RUN_TEST(test_apply_counter_wrap);
    RUN_TEST(test_apply_counter_out_of_period);
    RUN_TEST(test_apply_forwards_app_data);
    RUN_TEST(test_apply_type_mismatch);
    RUN_TEST(test_apply_without_context);
    RUN_TEST(test_apply_clears_previous_prelude);
    RUN_TEST(test_bind_then_set_prelude);
    RUN_TEST(test_set_prelude_detaches_previous_warning);
    RUN_TEST(test_bind_mismatch);
    RUN_TEST(test_set_prelude_without_descriptor);
    RUN_TEST(test_set_prelude_without_bind);
    RUN_TEST(test_set_prelude_out_of_period);
    RUN_TEST(test_counter_written_once_on_confirm);
    RUN_TEST(test_counter_unchanged_without_confirm);
    RUN_TEST(test_confirm_without_descriptor);
    RUN_TEST(test_descriptor_locked_while_in_use);
    return UNITY_END();
}
