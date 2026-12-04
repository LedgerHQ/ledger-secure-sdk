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

#include <limits.h>  // INT_MAX
#include <stddef.h>  // NULL
#include <stdint.h>  // SIZE_MAX
#include <string.h>  // memmove

#include "rlp_encoder.h"
#include "rlp_utils.h"

#define RLP_MAX_PAYLOAD 0xFFFFFFFFu
/* The header of the longest items: 1 prefix byte and 4 length bytes. */
#define RLP_MAX_HEADER  5

/* Number of bytes needed to write a length of 56 or more. */
static size_t length_size(uint32_t length)
{
    size_t size = 0;

    for (; length != 0; length >>= 8) {
        size++;
    }
    return size;
}

static size_t header_size(uint32_t payload_len)
{
    return (payload_len < RLP_LONG_FORM_MIN_LENGTH) ? 1 : 1 + length_size(payload_len);
}

static void write_header(uint8_t short_base, uint8_t long_base, uint32_t payload_len, uint8_t *out)
{
    if (payload_len < RLP_LONG_FORM_MIN_LENGTH) {
        out[0] = (uint8_t) (short_base + payload_len);
        return;
    }

    size_t size = length_size(payload_len);

    out[0] = (uint8_t) (long_base + size);
    for (size_t i = 0; i < size; i++) {
        out[1 + i] = (uint8_t) (payload_len >> (8 * (size - 1 - i)));
    }
}

size_t rlp_bytes_encoded_len(const uint8_t *data, size_t len)
{
    if (((uint64_t) len > RLP_MAX_PAYLOAD) || (len > SIZE_MAX - RLP_MAX_HEADER)) {
        return 0;
    }
    if ((len == 1) && (data != NULL) && (data[0] <= RLP_SINGLE_BYTE_MAX)) {
        return 1;
    }
    return header_size((uint32_t) len) + len;
}

size_t rlp_list_header_len(size_t payload_len)
{
    if ((uint64_t) payload_len > RLP_MAX_PAYLOAD) {
        return 0;
    }
    return header_size((uint32_t) payload_len);
}

int rlp_encode_bytes(const uint8_t *data, size_t len, uint8_t *out, size_t out_len)
{
    if (((data == NULL) && (len > 0)) || (out == NULL) || ((uint64_t) len > RLP_MAX_PAYLOAD)) {
        return -1;
    }

    size_t total = rlp_bytes_encoded_len(data, len);

    if ((total == 0) || (total > (size_t) INT_MAX) || (total > out_len)) {
        return -1;
    }

    // A single byte below 0x80 is its own encoding.
    if ((len == 1) && (data[0] <= RLP_SINGLE_BYTE_MAX)) {
        out[0] = data[0];
        return 1;
    }

    // Payload first, so that an input overlapping the output is moved before the header is written.
    if (len > 0) {
        memmove(out + total - len, data, len);
    }
    write_header(RLP_SHORT_STRING_BASE, RLP_LONG_STRING_BASE, (uint32_t) len, out);
    return (int) total;
}

int rlp_encode_uint(const uint8_t *be, size_t len, uint8_t *out, size_t out_len)
{
    if ((be == NULL) && (len > 0)) {
        return -1;
    }
    while ((len > 0) && (be[0] == 0)) {
        be++;
        len--;
    }
    return rlp_encode_bytes(be, len, out, out_len);
}

int rlp_encode_uint64(uint64_t value, uint8_t *out, size_t out_len)
{
    uint8_t bytes[sizeof(value)];

    for (size_t i = 0; i < sizeof(bytes); i++) {
        bytes[i] = (uint8_t) (value >> (8 * (sizeof(bytes) - 1 - i)));
    }
    return rlp_encode_uint(bytes, sizeof(bytes), out, out_len);
}

int rlp_encode_list_header(size_t payload_len, uint8_t *out, size_t out_len)
{
    size_t size = rlp_list_header_len(payload_len);

    if ((out == NULL) || (size == 0) || (size > out_len)) {
        return -1;
    }
    write_header(RLP_SHORT_LIST_BASE, RLP_LONG_LIST_BASE, (uint32_t) payload_len, out);
    return (int) size;
}
