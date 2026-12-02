/* Absolution dispatcher for base58 (decode/encode/round-trip). */

#include "mocks.h"
#include "parser.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "base58.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
    {.cla = 0x00, .ins = 0x02},
    {.cla = 0x00, .ins = 0x03},
};
FUZZ_COMMAND_COUNT();

/* Exact-size heap buffer, so that the sanitizer sees any access past the end. */
static void *alloc_exact(size_t size)
{
    void *p = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(p != NULL);
    return p;
}

/* What decodes is re-encoded to the same string. */
static void check_decode(const uint8_t *payload, size_t payload_len)
{
    char    *in  = alloc_exact(payload_len);
    uint8_t *out = alloc_exact(payload_len);

    if (payload_len > 0) {
        memcpy(in, payload, payload_len);
    }

    int decoded = base58_decode(in, payload_len, out, payload_len);

    if (decoded >= 0) {
        FUZZ_CHECK((size_t) decoded <= payload_len);
        /* A longer value, made of leading ones, cannot be encoded back. */
        if (decoded <= MAX_ENC_INPUT_SIZE) {
            char *again = alloc_exact(payload_len);
            int   len   = base58_encode(out, (size_t) decoded, again, payload_len);

            FUZZ_CHECK(len >= 0);
            FUZZ_CHECK((size_t) len == payload_len);
            FUZZ_CHECK(memcmp(again, in, payload_len) == 0);
            free(again);
        }
    }

    free(out);
    free(in);
}

/* The output never exceeds the buffer, and uses the alphabet only. */
static void check_encode(const uint8_t *payload, size_t payload_len)
{
    if (payload_len < 1) {
        return;
    }
    size_t         out_len = payload[0] % 200;
    const uint8_t *data    = payload + 1;
    size_t         len     = payload_len - 1;
    uint8_t       *in      = alloc_exact(len);
    char          *out     = alloc_exact(out_len);

    if (len > 0) {
        memcpy(in, data, len);
    }

    int written = base58_encode(in, len, out, out_len);

    if (written >= 0) {
        FUZZ_CHECK((size_t) written <= out_len);
        for (int i = 0; i < written; i++) {
            FUZZ_CHECK(strchr("123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz", out[i])
                       != NULL);
        }
    }

    free(out);
    free(in);
}

/* What encodes to at least 2 characters decodes back to the same bytes. */
static void check_round_trip(const uint8_t *payload, size_t payload_len)
{
    if (payload_len == 0 || payload_len > MAX_ENC_INPUT_SIZE) {
        return;
    }
    uint8_t *in      = alloc_exact(payload_len);
    char    *encoded = alloc_exact(MAX_DEC_INPUT_SIZE + 4);
    uint8_t *decoded = alloc_exact(MAX_DEC_INPUT_SIZE + 4);

    memcpy(in, payload, payload_len);

    int enc_len = base58_encode(in, payload_len, encoded, MAX_DEC_INPUT_SIZE + 4);
    FUZZ_CHECK(enc_len >= 0);

    /* The decoder refuses a single character. */
    if (enc_len >= 2) {
        int dec_len = base58_decode(encoded, (size_t) enc_len, decoded, MAX_DEC_INPUT_SIZE + 4);

        FUZZ_CHECK(dec_len >= 0);
        FUZZ_CHECK((size_t) dec_len == payload_len);
        FUZZ_CHECK(memcmp(decoded, in, payload_len) == 0);
    }

    free(decoded);
    free(encoded);
    free(in);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 2) {
        return;
    }

    uint8_t        mode        = fuzz_tail_ptr[0] % 3;
    const uint8_t *payload     = fuzz_tail_ptr + 1;
    size_t         payload_len = fuzz_tail_len - 1;

    switch (mode) {
        case 0:
            check_decode(payload, payload_len);
            break;
        case 1:
            check_encode(payload, payload_len);
            break;
        case 2:
            check_round_trip(payload, payload_len);
            break;
    }
}
