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

#include <stddef.h>  // size_t
#include <stdint.h>  // uint*_t

/**
 * @file base64.h
 * @brief Base64 encoding and decoding (RFC 4648).
 */

/**
 * Base64 alphabet and padding.
 *
 * The alphabet and the padding are independent: the standard alphabet uses '+' and '/', the URL
 * alphabet uses '-' and '_', and the padding appends '=' to complete the last group of 4
 * characters.
 */
typedef enum {
    BASE64_STANDARD_PADDED,    ///< Standard alphabet, with padding (RFC 4648 section 4).
    BASE64_STANDARD_UNPADDED,  ///< Standard alphabet, without padding.
    BASE64_URL_PADDED,         ///< URL alphabet, with padding (RFC 4648 section 5).
    BASE64_URL_UNPADDED,       ///< URL alphabet, without padding (RFC 4648 section 5, JWT).
} base64_variant_t;

/** Number of characters, without terminator, of @p n bytes encoded with padding. */
#define BASE64_PADDED_ENCODED_LEN(n) (4 * (((n) + 2) / 3))

/** Number of characters, without terminator, of @p n bytes encoded without padding. */
#define BASE64_UNPADDED_ENCODED_LEN(n) ((4 * (n) + 2) / 3)

/** Buffer size for @p n bytes encoded with padding, terminator included. */
#define BASE64_PADDED_ENCODED_SIZE(n) (BASE64_PADDED_ENCODED_LEN(n) + 1)

/** Buffer size for @p n bytes encoded without padding, terminator included. */
#define BASE64_UNPADDED_ENCODED_SIZE(n) (BASE64_UNPADDED_ENCODED_LEN(n) + 1)

/** Maximum number of bytes decoded from @p len characters. */
#define BASE64_DECODED_MAX_LEN(len) ((((len) + 3) / 4) * 3)

/**
 * Encode bytes in base 64.
 *
 * @param[in]  in
 *   Pointer to input byte buffer.
 * @param[in]  in_len
 *   Length of the input byte buffer.
 * @param[out] out
 *   Pointer to output string buffer. The string is null-terminated.
 * @param[in]  out_len
 *   Size of the output buffer, terminator included.
 * @param[in]  variant
 *   Alphabet and padding to use.
 *
 * @return number of characters written, terminator excluded, -1 otherwise (invalid parameter or
 * variant, or output buffer too small).
 */
int base64_encode(const uint8_t   *in,
                  size_t           in_len,
                  char            *out,
                  size_t           out_len,
                  base64_variant_t variant);

/**
 * Decode a base 64 string.
 *
 * The decoder is strict: it rejects characters outside the alphabet (whitespace included), missing,
 * extra or misplaced padding (padding is required by the padded variants and forbidden by the
 * unpadded ones), and encodings whose unused trailing bits are not zero.
 *
 * @param[in]  in
 *   Pointer to input string buffer. It does not need to be null-terminated.
 * @param[in]  in_len
 *   Length of the input string buffer.
 * @param[out] out
 *   Pointer to output byte buffer.
 * @param[in]  out_len
 *   Maximum length to write in output byte buffer.
 * @param[in]  variant
 *   Alphabet and padding expected.
 *
 * @return number of bytes decoded, -1 otherwise (invalid input or variant, or output buffer too
 * small). Bytes already written are zeroed on failure.
 */
int base64_decode(const char      *in,
                  size_t           in_len,
                  uint8_t         *out,
                  size_t           out_len,
                  base64_variant_t variant);
