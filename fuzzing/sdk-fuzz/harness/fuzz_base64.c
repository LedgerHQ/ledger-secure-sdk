/* Absolution dispatcher for base64 (decode/encode/round-trip/canonical form). */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "base64.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
    {.cla = 0x00, .ins = 0x02},
    {.cla = 0x00, .ins = 0x03},
};
FUZZ_COMMAND_COUNT();

/* Heap copy of exactly `size` bytes, so that the sanitizer sees any access past the end. */
static void *exact_copy(const void *data, size_t size)
{
    void *copy = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(copy != NULL);
    if (size > 0) {
        memcpy(copy, data, size);
    }
    return copy;
}

static const base64_variant_t variants[] = {
    BASE64_STANDARD_PADDED,
    BASE64_STANDARD_UNPADDED,
    BASE64_URL_PADDED,
    BASE64_URL_UNPADDED,
};

static size_t encoded_len(size_t len, base64_variant_t variant)
{
    bool padded = (variant == BASE64_STANDARD_PADDED) || (variant == BASE64_URL_PADDED);

    return padded ? BASE64_PADDED_ENCODED_LEN(len) : BASE64_UNPADDED_ENCODED_LEN(len);
}

/* Decoding arbitrary characters never overflows, and what decodes is in canonical form. */
static void check_decode(const uint8_t *data, size_t size, base64_variant_t variant)
{
    char    *in      = exact_copy(data, size);
    size_t   out_max = BASE64_DECODED_MAX_LEN(size);
    uint8_t *out     = malloc(out_max > 0 ? out_max : 1);
    FUZZ_CHECK(out != NULL);

    int decoded = base64_decode(in, size, out, out_max, variant);

    if (decoded >= 0) {
        FUZZ_CHECK((size_t) decoded <= out_max);

        size_t re_size = BASE64_PADDED_ENCODED_SIZE((size_t) decoded) + 2;
        char  *re      = malloc(re_size);
        FUZZ_CHECK(re != NULL);
        int re_len = base64_encode(out, (size_t) decoded, re, re_size, variant);
        FUZZ_CHECK(re_len >= 0);
        FUZZ_CHECK((size_t) re_len == size);
        FUZZ_CHECK(memcmp(re, in, size) == 0);
        free(re);
    }

    free(out);
    free(in);
}

/* Encoding then decoding gives back the input, with output buffers of exactly the right size. */
static void check_round_trip(const uint8_t *data, size_t size, base64_variant_t variant)
{
    uint8_t *in      = exact_copy(data, size);
    size_t   enc_len = encoded_len(size, variant);
    char    *encoded = malloc(enc_len + 1);
    FUZZ_CHECK(encoded != NULL);

    int written = base64_encode(in, size, encoded, enc_len + 1, variant);
    FUZZ_CHECK(written >= 0);
    FUZZ_CHECK((size_t) written == enc_len);
    FUZZ_CHECK(strlen(encoded) == enc_len);

    uint8_t *decoded = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(decoded != NULL);
    int back = base64_decode(encoded, enc_len, decoded, size, variant);
    FUZZ_CHECK(back >= 0);
    FUZZ_CHECK((size_t) back == size);
    FUZZ_CHECK(size == 0 || memcmp(decoded, in, size) == 0);

    free(decoded);
    free(encoded);
    free(in);
}

/* One byte short, both directions fail and nothing is written past the buffer. */
static void check_too_small(const uint8_t *data, size_t size, base64_variant_t variant)
{
    uint8_t *in      = exact_copy(data, size);
    size_t   enc_len = encoded_len(size, variant);
    char    *small   = malloc(enc_len > 0 ? enc_len : 1);
    FUZZ_CHECK(small != NULL);

    FUZZ_CHECK(base64_encode(in, size, small, enc_len, variant) == -1);
    free(small);

    if (size > 0) {
        char   encoded[BASE64_PADDED_ENCODED_SIZE(64)];
        size_t chunk = size > 64 ? 64 : size;
        int    len   = base64_encode(in, chunk, encoded, sizeof(encoded), variant);
        FUZZ_CHECK(len > 0);

        uint8_t *tiny = malloc(chunk - 1 > 0 ? chunk - 1 : 1);
        FUZZ_CHECK(tiny != NULL);
        FUZZ_CHECK(base64_decode(encoded, (size_t) len, tiny, chunk - 1, variant) == -1);
        free(tiny);
    }
    free(in);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 2) {
        return;
    }

    uint8_t          mode        = fuzz_tail_ptr[0] % 3;
    base64_variant_t variant     = variants[fuzz_tail_ptr[1] % 4];
    const uint8_t   *payload     = fuzz_tail_ptr + 2;
    size_t           payload_len = fuzz_tail_len - 2;

    switch (mode) {
        case 0:
            check_decode(payload, payload_len, variant);
            break;
        case 1:
            check_round_trip(payload, payload_len, variant);
            break;
        case 2:
            check_too_small(payload, payload_len, variant);
            break;
    }
}
