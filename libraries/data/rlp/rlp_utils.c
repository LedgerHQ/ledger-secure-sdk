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

#include <stdbool.h>  // bool
#include <stddef.h>   // NULL
#include <stdint.h>   // uint*_t

#include "rlp_utils.h"

/* Maximum number of length bytes following a long-form prefix. */
#define RLP_MAX_LEN_OF_BYTES 4

bool rlp_can_decode(const uint8_t *buffer, uint32_t buffer_len, bool *valid)
{
    if ((buffer == NULL) || (valid == NULL) || (buffer_len == 0)) {
        return false;
    }

    uint8_t prefix    = buffer[0];
    uint8_t long_base = 0;

    if ((prefix > RLP_SHORT_STRING_MAX) && (prefix <= RLP_LONG_STRING_MAX)) {
        long_base = RLP_LONG_STRING_BASE;
    }
    else if (prefix > RLP_SHORT_LIST_MAX) {
        long_base = RLP_LONG_LIST_BASE;
    }

    if (long_base != 0) {
        uint8_t len_of_bytes = prefix - long_base;

        if (len_of_bytes > RLP_MAX_LEN_OF_BYTES) {
            *valid = false;
            return true;
        }
        if (buffer_len < (uint32_t) (1 + len_of_bytes)) {
            return false;
        }
    }

    *valid = true;
    return true;
}

/* Decode a long-form header: the prefix is followed by big-endian length bytes. */
static bool rlp_decode_long_form(const uint8_t *buffer,
                                 uint32_t       buffer_len,
                                 uint8_t        long_base,
                                 uint32_t      *field_length,
                                 uint32_t      *offset)
{
    uint8_t  len_of_bytes = buffer[0] - long_base;
    uint32_t length       = 0;

    *offset = 1 + len_of_bytes;
    if ((buffer_len < *offset) || (len_of_bytes > RLP_MAX_LEN_OF_BYTES)) {
        return false;
    }

    for (uint8_t i = 1; i <= len_of_bytes; i++) {
        length = (length << 8) | buffer[i];
    }

    // Reject non-canonical lengths: a short-form length or a leading zero byte.
    if ((length < RLP_LONG_FORM_MIN_LENGTH) || (buffer[1] == 0)) {
        return false;
    }

    *field_length = length;
    return true;
}

bool rlp_decode_length(const uint8_t *buffer,
                       uint32_t       buffer_len,
                       uint32_t      *field_length,
                       uint32_t      *offset,
                       bool          *list)
{
    if ((buffer == NULL) || (field_length == NULL) || (offset == NULL) || (list == NULL)
        || (buffer_len == 0)) {
        return false;
    }

    uint8_t prefix = buffer[0];

    if (prefix <= RLP_SINGLE_BYTE_MAX) {
        *offset       = 0;
        *field_length = 1;
        *list         = false;
        return true;
    }
    if (prefix <= RLP_SHORT_STRING_MAX) {
        *offset       = 1;
        *field_length = prefix - RLP_SHORT_STRING_BASE;
        *list         = false;
        return true;
    }
    if (prefix <= RLP_LONG_STRING_MAX) {
        *list = false;
        return rlp_decode_long_form(buffer, buffer_len, RLP_LONG_STRING_BASE, field_length, offset);
    }
    if (prefix <= RLP_SHORT_LIST_MAX) {
        *offset       = 1;
        *field_length = prefix - RLP_SHORT_LIST_BASE;
        *list         = true;
        return true;
    }

    *list = true;
    return rlp_decode_long_form(buffer, buffer_len, RLP_LONG_LIST_BASE, field_length, offset);
}
