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
 * @file rlp_item.h
 * @brief Reading of RLP items and lists, with bounds checking.
 *
 * An item is either a string of bytes or a list of items. These functions find an item at the start
 * of a buffer, walk through the items of a list, and read integers. Nothing is copied: an item
 * points into the buffer it was read from.
 *
 * Reading is strict: an item must use its shortest encoding, the way Ethereum nodes require it. A
 * single byte below 0x80 is written as itself, a length is written without leading zero, and the
 * long form is used for lengths of 56 and above only. Integers have no leading zero byte, and zero
 * is the empty string.
 */

/** An RLP item found in a buffer. */
typedef struct {
    bool           is_list;  ///< true if the payload is a sequence of items, false if it is bytes.
    const uint8_t *payload;  ///< First byte of the payload, inside the buffer.
    uint32_t       payload_len;  ///< Length of the payload.
    uint32_t       item_len;  ///< Header and payload: number of bytes the item takes in the buffer.
} rlp_item_t;

/**
 * Read the item at the start of a buffer.
 *
 * Both the header and the whole payload must fit in the buffer. Bytes after the item are ignored.
 *
 * @param[in]  buffer
 *   Pointer to the encoded data.
 * @param[in]  buffer_len
 *   Number of bytes readable from @p buffer.
 * @param[out] item
 *   Item read.
 *
 * @return true if an item was read, false if the data is truncated, not strictly encoded, or a
 * parameter is invalid.
 */
bool rlp_item_read(const uint8_t *buffer, uint32_t buffer_len, rlp_item_t *item);

/** Result of rlp_list_next(). */
typedef enum {
    RLP_NEXT_ITEM,   ///< An item was read.
    RLP_NEXT_END,    ///< There are no more items.
    RLP_NEXT_ERROR,  ///< The data is invalid, or a parameter is invalid.
} rlp_next_t;

/**
 * Read the next item of a list.
 *
 * @param[in]     list
 *   List to walk through.
 * @param[in,out] offset
 *   Position in the payload of the list. Start with 0; it is moved past the item that was read.
 * @param[out]    item
 *   Item read.
 *
 * @return RLP_NEXT_ITEM, RLP_NEXT_END once the payload is used up, or RLP_NEXT_ERROR if an item
 * does not fit in what is left of the payload.
 */
rlp_next_t rlp_list_next(const rlp_item_t *list, uint32_t *offset, rlp_item_t *item);

/**
 * Read an item as an unsigned integer of at most 64 bits.
 *
 * @return true on success, false if the item is a list, is longer than 8 bytes, or has a leading
 * zero byte.
 */
bool rlp_item_to_uint64(const rlp_item_t *item, uint64_t *value);

/**
 * Read an item as a big-endian unsigned integer of any size, for instance to load a 256-bit value.
 *
 * @param[in]  item
 *   Item to read.
 * @param[out] bytes
 *   Start of the integer, without leading zero byte. Zero has no byte.
 * @param[out] len
 *   Number of bytes of the integer.
 *
 * @return true on success, false if the item is a list or has a leading zero byte.
 */
bool rlp_item_uint_bytes(const rlp_item_t *item, const uint8_t **bytes, uint32_t *len);
