/* Absolution dispatcher for RLP header decoding (decode_length/can_decode/round-trip). */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rlp_utils.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
    {.cla = 0x00, .ins = 0x02},
};
FUZZ_COMMAND_COUNT();

/* Header of an item with a `length` byte payload, as a reference encoder writes it. */
static size_t encode_header(uint8_t *out, bool list, uint32_t length)
{
    const uint8_t short_base = list ? RLP_SHORT_LIST_BASE : RLP_SHORT_STRING_BASE;
    const uint8_t long_base  = list ? RLP_LONG_LIST_BASE : RLP_LONG_STRING_BASE;

    if (length < RLP_LONG_FORM_MIN_LENGTH) {
        out[0] = (uint8_t) (short_base + length);
        return 1;
    }

    size_t len_of_bytes = 1;
    while ((len_of_bytes < 4) && (length >> (8 * len_of_bytes)) != 0) {
        len_of_bytes++;
    }
    out[0] = (uint8_t) (long_base + len_of_bytes);
    for (size_t i = 0; i < len_of_bytes; i++) {
        out[1 + i] = (uint8_t) (length >> (8 * (len_of_bytes - 1 - i)));
    }
    return 1 + len_of_bytes;
}

static void check_decode(const uint8_t *data, size_t size)
{
    /* Exact-size heap copy, so that the sanitizer sees any read past the announced length. */
    uint8_t *buffer = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(buffer != NULL);
    if (size > 0) {
        memcpy(buffer, data, size);
    }

    uint32_t field_length = 0;
    uint32_t offset       = 0;
    bool     list         = false;
    bool     valid        = false;

    bool decoded = rlp_decode_length(buffer, (uint32_t) size, &field_length, &offset, &list);
    bool can     = rlp_can_decode(buffer, (uint32_t) size, &valid);

    if (decoded) {
        FUZZ_CHECK(size > 0);
        FUZZ_CHECK(offset <= size);
        FUZZ_CHECK(offset <= 5);
        FUZZ_CHECK(list == (buffer[0] > RLP_LONG_STRING_MAX));
        /* A header that decodes is complete and uses a supported length size. */
        FUZZ_CHECK(can && valid);
        if (offset >= 2) {
            FUZZ_CHECK(field_length >= RLP_LONG_FORM_MIN_LENGTH);
        }
    }

    free(buffer);
}

static void check_round_trip(bool list, uint32_t length)
{
    uint8_t header[5];
    size_t  header_len = encode_header(header, list, length);

    /* Exact-size heap copy of the header alone: the payload must not be read. */
    uint8_t *buffer = malloc(header_len);
    FUZZ_CHECK(buffer != NULL);
    memcpy(buffer, header, header_len);

    uint32_t field_length = 0;
    uint32_t offset       = 0;
    bool     decoded_list = !list;

    bool decoded
        = rlp_decode_length(buffer, (uint32_t) header_len, &field_length, &offset, &decoded_list);
    FUZZ_CHECK(decoded);
    FUZZ_CHECK(offset == header_len);
    FUZZ_CHECK(field_length == length);
    FUZZ_CHECK(decoded_list == list);

    free(buffer);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 1) {
        return;
    }

    const uint8_t *payload     = fuzz_tail_ptr + 1;
    size_t         payload_len = fuzz_tail_len - 1;

    switch (fuzz_tail_ptr[0] % 2) {
        case 0:
            check_decode(payload, payload_len);
            break;
        case 1: {
            if (payload_len < 5) {
                break;
            }
            uint32_t length = ((uint32_t) payload[1] << 24) | ((uint32_t) payload[2] << 16)
                              | ((uint32_t) payload[3] << 8) | payload[4];
            check_round_trip((payload[0] & 1) != 0, length);
            break;
        }
    }
}
