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

#include <stddef.h>  // NULL

#include "rlp_item.h"
#include "rlp_utils.h"

bool rlp_item_read(const uint8_t *buffer, uint32_t buffer_len, rlp_item_t *item)
{
    uint32_t field_length = 0;
    uint32_t offset       = 0;
    bool     list         = false;

    if (item == NULL) {
        return false;
    }
    if (!rlp_decode_length(buffer, buffer_len, &field_length, &offset, &list)) {
        return false;
    }

    // The header is inside the buffer, so the subtraction cannot wrap.
    if (field_length > buffer_len - offset) {
        return false;
    }

    // A single byte below 0x80 is its own encoding.
    if (!list && (offset == 1) && (field_length == 1) && (buffer[1] <= RLP_SINGLE_BYTE_MAX)) {
        return false;
    }

    item->is_list     = list;
    item->payload     = buffer + offset;
    item->payload_len = field_length;
    item->item_len    = offset + field_length;
    return true;
}

rlp_next_t rlp_list_next(const rlp_item_t *list, uint32_t *offset, rlp_item_t *item)
{
    if ((list == NULL) || !list->is_list || (offset == NULL) || (item == NULL)
        || (*offset > list->payload_len)) {
        return RLP_NEXT_ERROR;
    }
    if (*offset == list->payload_len) {
        return RLP_NEXT_END;
    }
    if (!rlp_item_read(list->payload + *offset, list->payload_len - *offset, item)) {
        return RLP_NEXT_ERROR;
    }
    *offset += item->item_len;
    return RLP_NEXT_ITEM;
}

bool rlp_item_uint_bytes(const rlp_item_t *item, const uint8_t **bytes, uint32_t *len)
{
    if ((item == NULL) || (bytes == NULL) || (len == NULL) || item->is_list) {
        return false;
    }
    // Integers are written without leading zero.
    if ((item->payload_len > 0) && (item->payload[0] == 0)) {
        return false;
    }
    *bytes = item->payload;
    *len   = item->payload_len;
    return true;
}

bool rlp_item_to_uint64(const rlp_item_t *item, uint64_t *value)
{
    const uint8_t *bytes = NULL;
    uint32_t       len   = 0;
    uint64_t       v     = 0;

    if ((value == NULL) || !rlp_item_uint_bytes(item, &bytes, &len) || (len > sizeof(v))) {
        return false;
    }
    for (uint32_t i = 0; i < len; i++) {
        v = (v << 8) | bytes[i];
    }
    *value = v;
    return true;
}
