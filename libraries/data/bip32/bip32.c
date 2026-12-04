/*****************************************************************************
 *   (c) 2020 Ledger SAS.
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

#include <stdio.h>    // snprintf
#include <string.h>   // memcpy, memset, strlen
#include <stddef.h>   // size_t
#include <stdint.h>   // uint*_t
#include <stdbool.h>  // bool

#include "bip32.h"
#include "os_utils.h"

bool bip32_path_read(const uint8_t *in, size_t in_len, uint32_t *out, size_t out_len)
{
    if (in == 0 || in_len == 0) {
        return false;
    }

    if (out_len == 0 || out_len > MAX_BIP32_PATH) {
        return false;
    }

    size_t offset = 0;

    for (size_t i = 0; i < out_len; i++) {
        if (offset + 4 > in_len) {
            return false;
        }
        out[i] = U4BE(in, offset);
        offset += 4;
    }

    return true;
}

/* Append a string and its terminator, or clear the whole output and fail if it does not fit. */
static bool append(char *out, size_t out_len, size_t *offset, const char *text)
{
    size_t len = strlen(text);

    if (len >= out_len - *offset) {
        memset(out, 0, out_len);
        return false;
    }
    memcpy(out + *offset, text, len + 1);
    *offset += len;
    return true;
}

bool bip32_path_format(const uint32_t *bip32_path, size_t bip32_path_len, char *out, size_t out_len)
{
    if (bip32_path_len == 0 || bip32_path_len > MAX_BIP32_PATH) {
        return false;
    }
    if (out == NULL) {
        return false;
    }

    size_t offset = 0;

    for (size_t i = 0; i < bip32_path_len; i++) {
        char digits[11];  // Largest index: 2147483647

        snprintf(digits, sizeof(digits), "%u", bip32_path[i] & 0x7FFFFFFFu);
        if (!append(out, out_len, &offset, digits)) {
            return false;
        }

        if ((bip32_path[i] & 0x80000000u) != 0 && !append(out, out_len, &offset, "'")) {
            return false;
        }

        if (i != bip32_path_len - 1 && !append(out, out_len, &offset, "/")) {
            return false;
        }
    }

    return true;
}

bool bip32_path_format_simple(path_bip32_t *bip32, char *out, size_t out_len)
{
    if (bip32 == NULL || out == NULL || out_len == 0) {
        return false;
    }
    return bip32_path_format(bip32->path, bip32->length, out, out_len);
}
