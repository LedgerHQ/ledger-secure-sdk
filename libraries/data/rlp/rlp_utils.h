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

#pragma once

#include <stdbool.h>  // bool
#include <stddef.h>   // size_t
#include <stdint.h>   // uint*_t

/**
 * @file rlp_utils.h
 * @brief RLP (Recursive Length Prefix) header decoding.
 *
 * @see https://ethereum.org/en/developers/docs/data-structures-and-encoding/rlp/
 */

// String encoding thresholds
#define RLP_SINGLE_BYTE_MAX  0x7f  // Single byte values [0x00, 0x7f]
#define RLP_SHORT_STRING_MAX 0xb7  // Short string [0x80, 0xb7]
#define RLP_LONG_STRING_MAX  0xbf  // Long string [0xb8, 0xbf]

// List encoding thresholds
#define RLP_SHORT_LIST_MAX 0xf7  // Short list [0xc0, 0xf7]
#define RLP_LONG_LIST_MAX  0xfb  // Long list [0xf8, 0xfb] (32-bit limitation)

// String length prefixes
#define RLP_STR_LEN_OF_BYTES_1 0xb8  // Length encoded in 1 byte
#define RLP_STR_LEN_OF_BYTES_2 0xb9  // Length encoded in 2 bytes
#define RLP_STR_LEN_OF_BYTES_3 0xba  // Length encoded in 3 bytes
#define RLP_STR_LEN_OF_BYTES_4 0xbb  // Length encoded in 4 bytes (max supported)

// List length prefixes
#define RLP_LIST_LEN_OF_BYTES_1 0xf8  // Length encoded in 1 byte
#define RLP_LIST_LEN_OF_BYTES_2 0xf9  // Length encoded in 2 bytes
#define RLP_LIST_LEN_OF_BYTES_3 0xfa  // Length encoded in 3 bytes
#define RLP_LIST_LEN_OF_BYTES_4 0xfb  // Length encoded in 4 bytes (max supported)

// Base offsets for length calculations
#define RLP_SHORT_STRING_BASE 0x80  // Base for short string length
#define RLP_LONG_STRING_BASE  0xb7  // Base for long string offset
#define RLP_SHORT_LIST_BASE   0xc0  // Base for short list length
#define RLP_LONG_LIST_BASE    0xf7  // Base for long list offset

// Payloads of 0 to 55 bytes use the short form; longer ones use the long form.
#define RLP_LONG_FORM_MIN_LENGTH (RLP_LONG_STRING_BASE - RLP_SHORT_STRING_BASE + 1)

/**
 * Decode the header of an RLP item.
 *
 * Only the header is read (1 prefix byte, plus up to 4 length bytes). The payload is not checked
 * against @p buffer_len, and `offset + field_length` can overflow 32 bits: callers must check it.
 * Long-form lengths must be canonical (at least 56, no leading zero byte). Lengths needing more
 * than 4 bytes are rejected.
 *
 * @param[in]  buffer
 *   Pointer to the RLP item.
 * @param[in]  buffer_len
 *   Number of bytes readable from @p buffer.
 * @param[out] field_length
 *   Length of the item payload.
 * @param[out] offset
 *   Offset of the payload from @p buffer.
 * @param[out] list
 *   True if the item is a list, false if it is a string.
 *
 * @return true if the header is valid and fits in @p buffer_len. The outputs are meaningless
 * otherwise.
 */
bool rlp_decode_length(const uint8_t *buffer,
                       uint32_t       buffer_len,
                       uint32_t      *field_length,
                       uint32_t      *offset,
                       bool          *list);

/**
 * Tell whether the header of an RLP item is complete and uses a supported length size.
 *
 * @param[in]  buffer
 *   Pointer to the RLP item.
 * @param[in]  buffer_len
 *   Number of bytes readable from @p buffer.
 * @param[out] valid
 *   False if the length needs more than 4 bytes, true otherwise. Left untouched when the function
 *   returns false.
 *
 * @return true if @p valid was set, false if the header is incomplete or a parameter is invalid.
 */
bool rlp_can_decode(const uint8_t *buffer, uint32_t buffer_len, bool *valid);
