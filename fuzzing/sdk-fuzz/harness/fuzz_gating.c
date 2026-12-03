/* Absolution dispatcher for gating_handle_apdu, followed by the prelude application. */

#include "mocks.h"
#include "parser.h"

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "gating.h"
#include "gating_entrypoints.h"
#include "tlv_mutator.h"

/* This harness supplies its own LLVMFuzzerCustomMutator() below. */
#define FUZZ_APP_CUSTOM_MUTATOR
#include "fuzz_mutator.h"

#define N_TAGS(arr) (sizeof(arr) / sizeof((arr)[0]))

static const tlv_tag_info_t GATING_TAGS[] = {
    {0x01, 1,  1  }, /* TAG_STRUCTURE_TYPE    */
    {0x02, 1,  1  }, /* TAG_STRUCTURE_VERSION */
    {0x22, 1,  48 }, /* TAG_ADDRESS           */
    {0x23, 1,  8  }, /* TAG_CHAIN_ID          */
    {0x28, 1,  40 }, /* TAG_DOMAIN_HASH       */
    {0x2A, 1,  40 }, /* TAG_PRIMARY_TYPE_HASH */
    {0x40, 1,  40 }, /* TAG_SELECTOR          */
    {0x82, 1,  110}, /* TAG_INTRO_MSG         */
    {0x83, 1,  40 }, /* TAG_TINY_URL          */
    {0x84, 1,  1  }, /* TAG_TX_TYPE           */
    {0x15, 64, 72 }, /* TAG_DER_SIGNATURE     */
};

/* Harness input: [ctrl][cmd][p1][p2][TLV payload...]; only the TLV region is mutated. */
static size_t gating_mutate_input(uint8_t *input, size_t size, size_t max_size, unsigned int seed)
{
    if (size <= FUZZ_CTRL_LEN || max_size <= FUZZ_CTRL_LEN) {
        return size;
    }

    current_tlv_fuzz_config.tags_info = GATING_TAGS;
    current_tlv_fuzz_config.num_tags  = N_TAGS(GATING_TAGS);

    size_t tlv_size = tlv_custom_mutate(
        input + FUZZ_CTRL_LEN, size - FUZZ_CTRL_LEN, max_size - FUZZ_CTRL_LEN, seed);

    return FUZZ_CTRL_LEN + tlv_size;
}

size_t LLVMFuzzerCustomMutator(uint8_t *data, size_t size, size_t max_size, unsigned int seed)
{
    if ((seed & 1U) != 0) {
        return fuzz_custom_mutator(data, size, max_size, seed);
    }

    return fuzz_mutate_input_with(data, size, max_size, seed >> 1, gating_mutate_input);
}

/* ── App entrypoint stubs ────────────────────────────────────────────────── */

static uint8_t s_counter;

bool handle_gating_reception_allowed(void)
{
    return true;
}

bool handle_check_gating_descriptor(const gating_descriptor_t *descriptor)
{
    return descriptor->address_len <= sizeof(descriptor->address)
           && descriptor->selector_len <= sizeof(descriptor->selector);
}

bool handle_check_gating_transaction(const gating_descriptor_t *descriptor, const void *app_data)
{
    (void) descriptor;
    (void) app_data;
    return true;
}

uint8_t handle_gating_get_counter(void)
{
    return s_counter;
}

void handle_gating_set_counter(uint8_t counter)
{
    s_counter = counter;
}

/* ── Fuzz harness ────────────────────────────────────────────────────────── */

#include "fuzz_harness.h"

/* P1 covers the provide sub-command and unknown values.
 * P2=0x00 → single first chunk; any other P2 → the payload is split over a first chunk and a
 * P2=0x80 continuation, the first chunk header declaring the full length. */
const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x00, .p1_max = 0x02, .p2_max = 0x80},
};
FUZZ_COMMAND_COUNT();

#define GATING_MAX_CHUNK (OS_IO_SEPH_BUFFER_SIZE - 3 - 5)

void fuzz_app_reset(void)
{
    uint8_t dummy[2] = {0x00, 0x00};

    gating_clear();
    s_counter = 0;
    /* A zero total length resets the shared reassembly state. */
    gating_handle_apdu(dummy, sizeof(dummy), 0x01, 0x00);
}

void fuzz_app_dispatch(void *cmd)
{
    const command_t *c = (const command_t *) cmd;
    nbgl_warning_t   warning;

    if (!fuzz_tail_ptr || fuzz_tail_len == 0) {
        return;
    }

    size_t total = fuzz_tail_len > GATING_MAX_CHUNK ? GATING_MAX_CHUNK : fuzz_tail_len;
    if (c->p2 == 0x00) {
        uint8_t buf[2 + GATING_MAX_CHUNK];
        buf[0] = (uint8_t) (total >> 8);
        buf[1] = (uint8_t) (total & 0xFF);
        memcpy(buf + 2, fuzz_tail_ptr, total);
        gating_handle_apdu(buf, 2 + total, c->p1, 0x00);
    }
    else {
        size_t  first_len = total / 2;
        size_t  cont_len  = total - first_len;
        uint8_t first_buf[2 + GATING_MAX_CHUNK];
        first_buf[0] = (uint8_t) (total >> 8);
        first_buf[1] = (uint8_t) (total & 0xFF);
        memcpy(first_buf + 2, fuzz_tail_ptr, first_len);
        gating_handle_apdu(first_buf, 2 + first_len, c->p1, 0x00);
        if (cont_len > 0) {
            uint8_t cont_buf[GATING_MAX_CHUNK];
            memcpy(cont_buf, fuzz_tail_ptr + first_len, cont_len);
            gating_handle_apdu(cont_buf, cont_len, c->p1, 0x80);
        }
    }

    /* Drive the prelude construction on whatever descriptor was stored. */
    const gating_context_t ctx = {.type = (gating_tx_type_t) (c->p2 & 1), .app_data = NULL};
    memset(&warning, 0, sizeof(warning));
    if (gating_apply_warning(&warning, &ctx) && warning.prelude != NULL) {
        volatile size_t len = strlen(warning.prelude->description);
        (void) len;
    }
    gating_clear();
}
