/* Absolution dispatcher for RLP: header decoding, item reader and encoder. */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rlp_encoder.h"
#include "rlp_item.h"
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

#define MAX_DEPTH 64

/* Check that an item sits inside the buffer, and that encoding it again gives the same bytes. */
static void check_item(const uint8_t *buffer, size_t size, const rlp_item_t *item, unsigned depth)
{
    FUZZ_CHECK(item->item_len <= size);
    FUZZ_CHECK(item->payload >= buffer);
    FUZZ_CHECK(item->payload + item->payload_len <= buffer + size);
    FUZZ_CHECK(item->item_len == (uint32_t) (item->payload - buffer) + item->payload_len);

    /* The encoding is unique: whatever the reader accepts, the encoder reproduces. */
    uint8_t *again = malloc(item->item_len);
    FUZZ_CHECK(again != NULL);
    if (item->is_list) {
        int h = rlp_encode_list_header(item->payload_len, again, item->item_len);
        FUZZ_CHECK(h > 0);
        FUZZ_CHECK((uint32_t) h + item->payload_len == item->item_len);
        memcpy(again + h, item->payload, item->payload_len);
    }
    else {
        FUZZ_CHECK(rlp_encode_bytes(item->payload, item->payload_len, again, item->item_len)
                   == (int) item->item_len);
    }
    FUZZ_CHECK(memcmp(again, buffer, item->item_len) == 0);
    free(again);

    if (!item->is_list || depth >= MAX_DEPTH) {
        return;
    }

    uint32_t   offset = 0;
    uint32_t   seen   = 0;
    rlp_item_t child;
    rlp_next_t next;

    while ((next = rlp_list_next(item, &offset, &child)) == RLP_NEXT_ITEM) {
        FUZZ_CHECK(child.item_len > 0);
        FUZZ_CHECK(offset <= item->payload_len);
        seen += child.item_len;
        FUZZ_CHECK(seen == offset);
        check_item(item->payload + (offset - child.item_len),
                   item->payload_len - (offset - child.item_len),
                   &child,
                   depth + 1);
    }
    FUZZ_CHECK(next != RLP_NEXT_ITEM);
    if (next == RLP_NEXT_END) {
        FUZZ_CHECK(offset == item->payload_len);
    }
}

static void check_read(const uint8_t *data, size_t size)
{
    uint8_t *buffer = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(buffer != NULL);
    if (size > 0) {
        memcpy(buffer, data, size);
    }

    rlp_item_t item;
    if (rlp_item_read(buffer, (uint32_t) size, &item)) {
        FUZZ_CHECK(size > 0);
        check_item(buffer, size, &item, 0);

        uint64_t       value;
        const uint8_t *bytes;
        uint32_t       len;
        if (rlp_item_to_uint64(&item, &value)) {
            FUZZ_CHECK(!item.is_list);
            FUZZ_CHECK(item.payload_len <= 8);
        }
        if (rlp_item_uint_bytes(&item, &bytes, &len)) {
            FUZZ_CHECK(!item.is_list);
            FUZZ_CHECK((len == 0) || (bytes[0] != 0));
        }
    }
    free(buffer);
}

static void check_encode(const uint8_t *data, size_t size)
{
    /* Exact-size heap copies, so that the sanitizer sees any access past the buffers. */
    uint8_t *in = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(in != NULL);
    if (size > 0) {
        memcpy(in, data, size);
    }

    size_t   total = rlp_bytes_encoded_len(in, size);
    uint8_t *out   = malloc(total);
    FUZZ_CHECK(out != NULL);
    FUZZ_CHECK(rlp_encode_bytes(in, size, out, total) == (int) total);
    if (total > 0) {
        FUZZ_CHECK(rlp_encode_bytes(in, size, out, total - 1) == -1);
    }

    rlp_item_t item;
    FUZZ_CHECK(rlp_item_read(out, (uint32_t) total, &item));
    FUZZ_CHECK(!item.is_list);
    FUZZ_CHECK(item.item_len == total);
    FUZZ_CHECK(item.payload_len == size);
    FUZZ_CHECK((size == 0) || (memcmp(item.payload, in, size) == 0));
    free(out);

    /* Integers: leading zeros are stripped, the reader gives the stripped bytes back. */
    size_t skip = 0;
    while ((skip < size) && (in[skip] == 0)) {
        skip++;
    }
    total = rlp_bytes_encoded_len(in + skip, size - skip);
    out   = malloc(total);
    FUZZ_CHECK(out != NULL);
    FUZZ_CHECK(rlp_encode_uint(in, size, out, total) == (int) total);
    FUZZ_CHECK(rlp_item_read(out, (uint32_t) total, &item));

    const uint8_t *bytes;
    uint32_t       len;
    FUZZ_CHECK(rlp_item_uint_bytes(&item, &bytes, &len));
    FUZZ_CHECK(len == size - skip);
    FUZZ_CHECK((len == 0) || (memcmp(bytes, in + skip, len) == 0));
    free(out);
    free(in);
}

static void check_encode_values(uint64_t value, uint32_t payload_len)
{
    uint8_t    out[9];
    int        n = rlp_encode_uint64(value, out, sizeof(out));
    rlp_item_t item;
    uint64_t   back = ~value;

    FUZZ_CHECK(n > 0);
    FUZZ_CHECK(rlp_item_read(out, (uint32_t) n, &item));
    FUZZ_CHECK(item.item_len == (uint32_t) n);
    FUZZ_CHECK(rlp_item_to_uint64(&item, &back));
    FUZZ_CHECK(back == value);

    /* The list header must match the reference encoder. */
    uint8_t reference[5];
    size_t  ref_len = encode_header(reference, true, payload_len);
    uint8_t header[5];
    int     h = rlp_encode_list_header(payload_len, header, sizeof(header));
    FUZZ_CHECK(h == (int) ref_len);
    FUZZ_CHECK(rlp_list_header_len(payload_len) == ref_len);
    FUZZ_CHECK(memcmp(header, reference, ref_len) == 0);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 1) {
        return;
    }

    const uint8_t *payload     = fuzz_tail_ptr + 1;
    size_t         payload_len = fuzz_tail_len - 1;

    switch (fuzz_tail_ptr[0] % 4) {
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
        case 2:
            check_read(payload, payload_len);
            break;
        case 3: {
            check_encode(payload, payload_len);
            if (payload_len >= 12) {
                uint64_t value = 0;
                for (size_t i = 0; i < 8; i++) {
                    value = (value << 8) | payload[i];
                }
                uint32_t length = ((uint32_t) payload[8] << 24) | ((uint32_t) payload[9] << 16)
                                  | ((uint32_t) payload[10] << 8) | payload[11];
                check_encode_values(value, length);
            }
            break;
        }
    }
}
