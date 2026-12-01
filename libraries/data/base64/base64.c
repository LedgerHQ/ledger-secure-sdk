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

#include <limits.h>   // INT_MAX
#include <stdbool.h>  // bool
#include <stddef.h>   // size_t, NULL
#include <stdint.h>   // uint*_t
#include <string.h>   // memset

#include "base64.h"

#define BASE64_PAD '='

static const char base64_alphabet[64] = {
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 'a', 'b', 'c', 'd', 'e', 'f',
    'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v',
    'w', 'x', 'y', 'z', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '+', '/',
};

static bool is_valid(base64_variant_t variant)
{
    return (variant == BASE64_STANDARD_PADDED) || (variant == BASE64_STANDARD_UNPADDED)
           || (variant == BASE64_URL_PADDED) || (variant == BASE64_URL_UNPADDED);
}

static bool uses_url_alphabet(base64_variant_t variant)
{
    return (variant == BASE64_URL_PADDED) || (variant == BASE64_URL_UNPADDED);
}

static bool uses_padding(base64_variant_t variant)
{
    return (variant == BASE64_STANDARD_PADDED) || (variant == BASE64_URL_PADDED);
}

static char encode_sextet(uint8_t value, base64_variant_t variant)
{
    char c = base64_alphabet[value & 0x3F];

    if (uses_url_alphabet(variant)) {
        if (c == '+') {
            return '-';
        }
        if (c == '/') {
            return '_';
        }
    }
    return c;
}

/* Value of a base 64 character, or -1 if it is not part of the alphabet. */
static int decode_char(char c, base64_variant_t variant)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == (uses_url_alphabet(variant) ? '-' : '+')) {
        return 62;
    }
    if (c == (uses_url_alphabet(variant) ? '_' : '/')) {
        return 63;
    }
    return -1;
}

int base64_encode(const uint8_t   *in,
                  size_t           in_len,
                  char            *out,
                  size_t           out_len,
                  base64_variant_t variant)
{
    size_t encoded_len;
    size_t o = 0;

    if (((in == NULL) && (in_len > 0)) || (out == NULL) || (out_len == 0) || !is_valid(variant)) {
        return -1;
    }
    if (in_len > (size_t) INT_MAX / 2) {
        return -1;
    }

    encoded_len = uses_padding(variant) ? BASE64_PADDED_ENCODED_LEN(in_len)
                                        : BASE64_UNPADDED_ENCODED_LEN(in_len);
    if (encoded_len >= out_len) {
        return -1;
    }

    for (size_t i = 0; i < in_len; i += 3) {
        size_t   remaining = in_len - i;
        uint32_t triple    = (uint32_t) in[i] << 16;

        if (remaining > 1) {
            triple |= (uint32_t) in[i + 1] << 8;
        }
        if (remaining > 2) {
            triple |= in[i + 2];
        }

        out[o++] = encode_sextet(triple >> 18, variant);
        out[o++] = encode_sextet(triple >> 12, variant);
        if (remaining > 1) {
            out[o++] = encode_sextet(triple >> 6, variant);
        }
        else if (uses_padding(variant)) {
            out[o++] = BASE64_PAD;
        }
        if (remaining > 2) {
            out[o++] = encode_sextet(triple, variant);
        }
        else if (uses_padding(variant)) {
            out[o++] = BASE64_PAD;
        }
    }
    out[o] = '\0';

    return (int) o;
}

int base64_decode(const char      *in,
                  size_t           in_len,
                  uint8_t         *out,
                  size_t           out_len,
                  base64_variant_t variant)
{
    size_t data_len = in_len;
    size_t decoded_len;
    size_t o = 0;

    if (((in == NULL) && (in_len > 0)) || ((out == NULL) && (out_len > 0)) || !is_valid(variant)) {
        return -1;
    }
    if (in_len > (size_t) INT_MAX) {
        return -1;
    }

    if (uses_padding(variant)) {
        // The padded form is a whole number of 4-character groups, with at most 2 '=' at the end.
        if ((in_len % 4) != 0) {
            return -1;
        }
        if ((data_len > 0) && (in[data_len - 1] == BASE64_PAD)) {
            data_len--;
            if ((data_len > 0) && (in[data_len - 1] == BASE64_PAD)) {
                data_len--;
            }
        }
    }
    if ((data_len % 4) == 1) {
        return -1;
    }

    decoded_len = (data_len / 4) * 3 + (((data_len % 4) * 6) / 8);
    if (decoded_len > out_len) {
        return -1;
    }

    for (size_t i = 0; i < data_len; i += 4) {
        size_t   group = (data_len - i < 4) ? (data_len - i) : 4;
        uint32_t bits  = 0;

        for (size_t j = 0; j < 4; j++) {
            int v = 0;

            if (j < group) {
                v = decode_char(in[i + j], variant);
                if (v < 0) {
                    goto error;
                }
            }
            bits = (bits << 6) | (uint32_t) v;
        }

        // Unused trailing bits of a partial group must be zero: 4 bits after 2 characters,
        // 2 bits after 3 characters.
        if (((group == 2) && (((bits >> 12) & 0x0F) != 0))
            || ((group == 3) && (((bits >> 6) & 0x03) != 0))) {
            goto error;
        }
        out[o++] = (uint8_t) (bits >> 16);
        if (group > 2) {
            out[o++] = (uint8_t) (bits >> 8);
        }
        if (group > 3) {
            out[o++] = (uint8_t) bits;
        }
    }

    return (int) o;

error:
    // Do not leave a partial decoding behind.
    if (o > 0) {
        memset(out, 0, o);
    }
    return -1;
}
