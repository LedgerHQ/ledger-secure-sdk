/*****************************************************************************
 *   (c) 2026 Ledger SAS.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *****************************************************************************/

/**
 * @file gating.c
 * @brief Gating descriptor reception and prelude display
 *
 * The SDK APDU (HAVE_GATING_APDU) is routed on P1:
 *
 *  - P1 0x01  → Provide Gating descriptor, chunked as described in apdu_chunks.h
 *
 * The descriptor is signed by a PKI certificate with the GATED_SIGNING key usage. The fields
 * that depend on the blockchain (address format, selector, chain id) are checked by the app
 * through the callbacks of gating_entrypoints.h.
 */

/* Includes ------------------------------------------------------------------*/
#include <stdio.h>
#include <string.h>
#include "os_apdu.h"
#include "os_helpers.h"
#include "os_pki.h"
#include "os_print.h"
#include "os_utils.h"
#include "cx.h"
#include "ledger_pki.h"
#include "status_words.h"
#include "tlv_library.h"
#include "apdu_chunks.h"
#include "gating.h"
#include "gating_entrypoints.h"
#include "glyphs.h"

#if defined(HAVE_GATING)

/* Private defines------------------------------------------------------------*/
#define P1_PROVIDE_DESCRIPTOR 0x01

#define TYPE_GATED_SIGNING 0x0D
#define GATING_VERSION     0x01

#define URL_SCHEME "https://"

/* Private types, structures, unions -----------------------------------------*/
typedef enum {
    GATING_STATE_EMPTY,
    GATING_STATE_RECEIVED,
    GATING_STATE_IN_USE,  ///< Referenced by the prelude of an ongoing review
} gating_state_t;

typedef struct {
    TLV_reception_t      received_tags;
    gating_descriptor_t *descriptor;
    uint8_t              structure_type;
    uint8_t              structure_version;
    buffer_t             signature;
    cx_sha256_t          hash_ctx;
} gating_parser_ctx_t;

/* Private variables ---------------------------------------------------------*/
static gating_descriptor_t s_descriptor = {0};
static gating_state_t      s_state      = GATING_STATE_EMPTY;
// Display counter to persist once the signature is approved, 0 if none
static uint8_t               s_next_counter    = 0;
static nbgl_warning_t       *s_prelude_warning = NULL;
static nbgl_preludeDetails_t s_prelude_details = {0};
static nbgl_genericDetails_t s_generic_details = {0};
#ifdef SCREEN_SIZE_WALLET
static char s_qr_url[sizeof(URL_SCHEME) + GATING_TINY_URL_MAX_SIZE] = {0};
#endif

/* Private functions ---------------------------------------------------------*/

static bool handle_structure_type(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    return get_uint8_t_from_tlv_data(data, &ctx->structure_type);
}

static bool handle_structure_version(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    return get_uint8_t_from_tlv_data(data, &ctx->structure_version);
}

static bool handle_address(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx     = ctx_ptr;
    buffer_t             address = {0};

    if (!get_buffer_from_tlv_data(
            data, &address, GATING_ADDRESS_MIN_SIZE, GATING_ADDRESS_MAX_SIZE)) {
        PRINTF("[Gating] ADDRESS: invalid size\n");
        return false;
    }
    memmove(ctx->descriptor->address, address.ptr, address.size);
    ctx->descriptor->address_len = (uint8_t) address.size;
    return true;
}

static bool handle_chain_id(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    return get_uint64_t_from_tlv_data(data, &ctx->descriptor->chain_id);
}

static bool handle_selector(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx      = ctx_ptr;
    buffer_t             selector = {0};

    if (!get_buffer_from_tlv_data(
            data, &selector, GATING_SELECTOR_MIN_SIZE, GATING_SELECTOR_MAX_SIZE)) {
        PRINTF("[Gating] SELECTOR: invalid size\n");
        return false;
    }
    memmove(ctx->descriptor->selector, selector.ptr, selector.size);
    ctx->descriptor->selector_len = (uint8_t) selector.size;
    return true;
}

static bool handle_domain_hash(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx  = ctx_ptr;
    buffer_t             hash = {0};

    if (!get_buffer_from_tlv_data(data, &hash, GATING_HASH_SIZE, GATING_HASH_SIZE)) {
        PRINTF("[Gating] DOMAIN_HASH: invalid size\n");
        return false;
    }
    memmove(ctx->descriptor->domain_hash, hash.ptr, GATING_HASH_SIZE);
    return true;
}

static bool handle_primary_type_hash(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx  = ctx_ptr;
    buffer_t             hash = {0};

    if (!get_buffer_from_tlv_data(data, &hash, GATING_HASH_SIZE, GATING_HASH_SIZE)) {
        PRINTF("[Gating] PRIMARY_TYPE_HASH: invalid size\n");
        return false;
    }
    memmove(ctx->descriptor->primary_type_hash, hash.ptr, GATING_HASH_SIZE);
    return true;
}

static bool get_printable_string(const tlv_data_t *data, char *out, uint16_t out_size)
{
    if (!get_string_from_tlv_data(data, out, 1, out_size)) {
        return false;
    }
    return is_printable_string(out, strlen(out));
}

static bool handle_intro_msg(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    if (!get_printable_string(
            data, ctx->descriptor->intro_msg, sizeof(ctx->descriptor->intro_msg))) {
        PRINTF("[Gating] INTRO_MSG: invalid\n");
        return false;
    }
    return true;
}

static bool handle_tiny_url(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    if (!get_printable_string(data, ctx->descriptor->tiny_url, sizeof(ctx->descriptor->tiny_url))) {
        PRINTF("[Gating] TINY_URL: invalid\n");
        return false;
    }
    return true;
}

static bool handle_tx_type(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx   = ctx_ptr;
    uint8_t              value = 0;

    if (!get_uint8_t_from_tlv_data(data, &value) || (value >= GATING_TX_TYPE_COUNT)) {
        PRINTF("[Gating] TX_TYPE: invalid\n");
        return false;
    }
    ctx->descriptor->tx_type = (gating_tx_type_t) value;
    return true;
}

static bool handle_signature(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    return get_buffer_from_tlv_data(data,
                                    &ctx->signature,
                                    CX_ECDSA_SHA256_SIG_MIN_ASN1_LENGTH,
                                    CX_ECDSA_SHA256_SIG_MAX_ASN1_LENGTH);
}

static bool handle_common(const tlv_data_t *data, void *ctx_ptr);

// clang-format off
#define GATING_TLV_TAGS(X)                                                        \
    X(0x01, TAG_STRUCTURE_TYPE,    handle_structure_type,    ENFORCE_UNIQUE_TAG) \
    X(0x02, TAG_STRUCTURE_VERSION, handle_structure_version, ENFORCE_UNIQUE_TAG) \
    X(0x22, TAG_ADDRESS,           handle_address,           ENFORCE_UNIQUE_TAG) \
    X(0x23, TAG_CHAIN_ID,          handle_chain_id,          ENFORCE_UNIQUE_TAG) \
    X(0x28, TAG_DOMAIN_HASH,       handle_domain_hash,       ENFORCE_UNIQUE_TAG) \
    X(0x2A, TAG_PRIMARY_TYPE_HASH, handle_primary_type_hash, ENFORCE_UNIQUE_TAG) \
    X(0x40, TAG_SELECTOR,          handle_selector,          ENFORCE_UNIQUE_TAG) \
    X(0x82, TAG_INTRO_MSG,         handle_intro_msg,         ENFORCE_UNIQUE_TAG) \
    X(0x83, TAG_TINY_URL,          handle_tiny_url,          ENFORCE_UNIQUE_TAG) \
    X(0x84, TAG_TX_TYPE,           handle_tx_type,           ENFORCE_UNIQUE_TAG) \
    X(0x15, TAG_DER_SIGNATURE,     handle_signature,         ENFORCE_UNIQUE_TAG)
// clang-format on

DEFINE_TLV_PARSER(GATING_TLV_TAGS, &handle_common, parse_gating_tlv)

/**
 * @brief Hash every field but the signature.
 */
static bool handle_common(const tlv_data_t *data, void *ctx_ptr)
{
    gating_parser_ctx_t *ctx = ctx_ptr;

    if (data->tag != TAG_DER_SIGNATURE) {
        if (cx_hash_update((cx_hash_t *) &ctx->hash_ctx, data->raw.ptr, data->raw.size) != CX_OK) {
            return false;
        }
    }
    return true;
}

static bool verify_struct(const gating_parser_ctx_t *ctx)
{
    if (!TLV_CHECK_RECEIVED_TAGS(ctx->received_tags,
                                 TAG_STRUCTURE_TYPE,
                                 TAG_STRUCTURE_VERSION,
                                 TAG_TX_TYPE,
                                 TAG_INTRO_MSG,
                                 TAG_TINY_URL,
                                 TAG_DER_SIGNATURE)) {
        PRINTF("[Gating] Missing mandatory tags\n");
        return false;
    }
    if (ctx->structure_type != TYPE_GATED_SIGNING) {
        PRINTF("[Gating] Unexpected struct type %u\n", ctx->structure_type);
        return false;
    }
    if (ctx->structure_version != GATING_VERSION) {
        PRINTF("[Gating] Unsupported version %u\n", ctx->structure_version);
        return false;
    }
    return true;
}

static bool verify_signature(gating_parser_ctx_t *ctx)
{
    uint8_t    tlv_hash[CX_SHA256_SIZE] = {0};
    buffer_t   hash                     = {.ptr = tlv_hash, .size = sizeof(tlv_hash)};
    uint8_t    expected_key_usage       = CERTIFICATE_PUBLIC_KEY_USAGE_GATED_SIGNING;
    cx_curve_t expected_curve           = CX_CURVE_SECP256K1;

    if (cx_hash_final((cx_hash_t *) &ctx->hash_ctx, tlv_hash) != CX_OK) {
        return false;
    }
    if (check_signature_with_pki(hash, &expected_key_usage, &expected_curve, ctx->signature)
        != CHECK_SIGNATURE_WITH_PKI_SUCCESS) {
        PRINTF("[Gating] Invalid signature\n");
        return false;
    }
    return true;
}

static void detach_prelude(void)
{
    if (s_prelude_warning != NULL) {
        if (s_prelude_warning->prelude == &s_prelude_details) {
            s_prelude_warning->prelude = NULL;
        }
        s_prelude_warning = NULL;
    }
}

static void set_prelude(nbgl_warning_t *warning)
{
    explicit_bzero(&s_prelude_details, sizeof(s_prelude_details));
    explicit_bzero(&s_generic_details, sizeof(s_generic_details));

    s_generic_details.title = "Discover safer signing";
#ifdef SCREEN_SIZE_WALLET
    // The QR code needs a scheme to be opened as a link
    snprintf(s_qr_url,
             sizeof(s_qr_url),
             "%s%s",
             (strstr(s_descriptor.tiny_url, "://") == NULL) ? URL_SCHEME : "",
             s_descriptor.tiny_url);
    s_generic_details.type            = QRCODE_WARNING;
    s_generic_details.qrCode.url      = s_qr_url;
    s_generic_details.qrCode.text1    = s_descriptor.tiny_url;
    s_generic_details.qrCode.text2    = "Discover a safer way to sign your transactions";
    s_generic_details.qrCode.centered = true;
#endif

    s_prelude_details.icon = &LARGE_LEDGER_ICON;
#ifdef SCREEN_SIZE_WALLET
    s_prelude_details.title       = "There is a safer\nway to sign";
    s_prelude_details.description = s_descriptor.intro_msg;
#else
    s_prelude_details.title       = "\bA safer way exists:";
    s_prelude_details.description = s_descriptor.tiny_url;
#endif
    s_prelude_details.buttonText = "Learn more";
    s_prelude_details.footerText = "Continue to blind signing";
    s_prelude_details.details    = &s_generic_details;

    warning->prelude  = &s_prelude_details;
    s_prelude_warning = warning;
}

/* Exported functions --------------------------------------------------------*/
gating_status_t gating_provide_descriptor(const buffer_t *payload)
{
    gating_parser_ctx_t ctx = {0};

    // The review on screen points into the stored descriptor
    if ((s_state == GATING_STATE_IN_USE) || !handle_gating_reception_allowed()) {
        return GATING_NOT_ALLOWED;
    }
    gating_clear();
    ctx.descriptor = &s_descriptor;

    if ((cx_sha256_init_no_throw(&ctx.hash_ctx) != CX_OK)
        || !parse_gating_tlv(payload, &ctx, &ctx.received_tags) || !verify_struct(&ctx)) {
        gating_clear();
        return GATING_INVALID_DESCRIPTOR;
    }
    if (!verify_signature(&ctx)) {
        gating_clear();
        return GATING_INVALID_SIGNATURE;
    }
    s_descriptor.chain_id_received    = TLV_CHECK_RECEIVED_TAGS(ctx.received_tags, TAG_CHAIN_ID);
    s_descriptor.domain_hash_received = TLV_CHECK_RECEIVED_TAGS(ctx.received_tags, TAG_DOMAIN_HASH);
    s_descriptor.primary_type_hash_received
        = TLV_CHECK_RECEIVED_TAGS(ctx.received_tags, TAG_PRIMARY_TYPE_HASH);

    if (!handle_check_gating_descriptor(&s_descriptor)) {
        PRINTF("[Gating] Descriptor rejected by the app\n");
        gating_clear();
        return GATING_INVALID_DESCRIPTOR;
    }
    s_state = GATING_STATE_RECEIVED;
    return GATING_SUCCESS;
}

uint16_t gating_status_to_sw(gating_status_t status)
{
    switch (status) {
        case GATING_SUCCESS:
            return SWO_SUCCESS;
        case GATING_NOT_ALLOWED:
            return SWO_COMMAND_NOT_ALLOWED;
        case GATING_INVALID_SIGNATURE:
            return SWO_SECURITY_CONDITION_NOT_SATISFIED;
        case GATING_INVALID_DESCRIPTOR:
            return SWO_INCORRECT_DATA;
        default:
            return SWO_INCORRECT_DATA;
    }
}

#if defined(HAVE_GATING_APDU)
bolos_err_t gating_handle_apdu(const uint8_t *buffer, size_t buffer_len, uint8_t p1, uint8_t p2)
{
    uint8_t *payload     = NULL;
    size_t   payload_len = 0;

    switch (p1) {
        case P1_PROVIDE_DESCRIPTOR:
            switch (apdu_chunks_reassemble(
                APDU_CHUNKS_OWNER_GATING, buffer, buffer_len, p2, &payload, &payload_len)) {
                case APDU_CHUNKS_ERROR:
                    return SWO_INCORRECT_DATA;
                case APDU_CHUNKS_PENDING:
                    return SWO_SUCCESS;
                case APDU_CHUNKS_COMPLETE:
                    break;
            }
            return gating_status_to_sw(gating_provide_descriptor(
                &(const buffer_t){.ptr = payload, .size = payload_len, .offset = 0}));
        default:
            return SWO_WRONG_P1_P2;
    }
}
#endif  // HAVE_GATING_APDU

bool gating_bind(const gating_context_t *ctx)
{
    if (s_state == GATING_STATE_EMPTY) {
        return true;
    }
    if (s_state == GATING_STATE_IN_USE) {
        PRINTF("[Gating] Descriptor already bound, gating_clear() was not called\n");
        return false;
    }
    if ((ctx == NULL) || (ctx->type != s_descriptor.tx_type)) {
        PRINTF("[Gating] Descriptor type does not match the operation\n");
        return false;
    }
    if (!handle_check_gating_transaction(&s_descriptor, ctx->app_data)) {
        PRINTF("[Gating] Descriptor does not match the operation\n");
        return false;
    }
    s_state = GATING_STATE_IN_USE;

    // Stored counter in 1..GATING_DISPLAY_PERIOD, the prelude is set on 1
    s_next_counter = (handle_gating_get_counter() % GATING_DISPLAY_PERIOD) + 1;
    return true;
}

void gating_set_prelude(nbgl_warning_t *warning)
{
    detach_prelude();
    warning->predefinedSet |= (1 << GATED_SIGNING_WARN);
    warning->prelude = NULL;
    if ((s_state == GATING_STATE_IN_USE) && (s_next_counter == 1)) {
        set_prelude(warning);
    }
}

bool gating_apply_warning(nbgl_warning_t *warning, const gating_context_t *ctx)
{
    warning->prelude = NULL;
    if (!gating_bind(ctx)) {
        return false;
    }
    gating_set_prelude(warning);
    return true;
}

void gating_on_approval(void)
{
    if (s_next_counter != 0) {
        handle_gating_set_counter(s_next_counter);
        s_next_counter = 0;
    }
}

void gating_clear(void)
{
    detach_prelude();
    explicit_bzero(&s_prelude_details, sizeof(s_prelude_details));
    explicit_bzero(&s_generic_details, sizeof(s_generic_details));
#ifdef SCREEN_SIZE_WALLET
    explicit_bzero(s_qr_url, sizeof(s_qr_url));
#endif
    explicit_bzero(&s_descriptor, sizeof(s_descriptor));
    s_next_counter = 0;
    s_state        = GATING_STATE_EMPTY;
}

bool gating_is_received(void)
{
    return s_state != GATING_STATE_EMPTY;
}

#endif  // HAVE_GATING
