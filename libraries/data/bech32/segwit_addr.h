/* Copyright (c) 2017, 2021 Pieter Wuille
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#pragma once

#include <stddef.h>  // size_t
#include <stdint.h>  // uint*_t

/**
 * @file segwit_addr.h
 * @brief Bech32 (BIP 173), Bech32m (BIP 350) and SegWit address encoding.
 */

/** Supported encodings. */
typedef enum {
    BECH32_ENCODING_NONE,
    BECH32_ENCODING_BECH32,
    BECH32_ENCODING_BECH32M
} bech32_encoding;

/**
 * Encode a SegWit address.
 *
 * @param[out] output
 *   Buffer of at least 73 + strlen(hrp) bytes, receiving the null-terminated address.
 * @param[in]  hrp
 *   Null-terminated human readable part (chain or network specific), lowercase.
 * @param[in]  ver
 *   Witness program version, from 0 to 16. Version 0 uses Bech32, the others Bech32m.
 * @param[in]  prog
 *   Witness program bytes.
 * @param[in]  prog_len
 *   Number of bytes in @p prog: 2 to 40, and 20 or 32 for version 0.
 *
 * @return 1 if successful, 0 otherwise.
 */
int segwit_addr_encode(char          *output,
                       const char    *hrp,
                       int            ver,
                       const uint8_t *prog,
                       size_t         prog_len);

/**
 * Decode a SegWit address.
 *
 * @param[out] ver
 *   Witness program version, from 0 to 16.
 * @param[out] prog
 *   Buffer of at least 40 bytes, receiving the witness program.
 * @param[out] prog_len
 *   Number of bytes written to @p prog.
 * @param[in]  hrp
 *   Null-terminated human readable part the address must carry.
 * @param[in]  addr
 *   Null-terminated address.
 *
 * @return 1 if successful, 0 otherwise.
 */
int segwit_addr_decode(int        *ver,
                       uint8_t    *prog,
                       size_t     *prog_len,
                       const char *hrp,
                       const char *addr);

/**
 * Encode a Bech32 or Bech32m string.
 *
 * @param[out] output
 *   Buffer of at least strlen(hrp) + data_len + 8 bytes, receiving the null-terminated string.
 * @param[in]  hrp
 *   Null-terminated human readable part, lowercase printable ASCII.
 * @param[in]  data
 *   Array of 5-bit values.
 * @param[in]  data_len
 *   Number of values in @p data.
 * @param[in]  enc
 *   BECH32_ENCODING_BECH32 or BECH32_ENCODING_BECH32M.
 *
 * @return 1 if successful, 0 otherwise (the whole string is limited to 90 characters).
 */
int bech32_encode(char           *output,
                  const char     *hrp,
                  const uint8_t  *data,
                  size_t          data_len,
                  bech32_encoding enc);

/**
 * Decode a Bech32 or Bech32m string.
 *
 * @param[out] hrp
 *   Buffer of at least strlen(input) - 6 bytes (84 bytes always suffice), receiving the
 *   null-terminated lowercase human readable part. Empty on failure.
 * @param[out] data
 *   Buffer of at least strlen(input) - 8 bytes, receiving the 5-bit values.
 * @param[out] data_len
 *   Number of values written to @p data, 0 on failure.
 * @param[in]  input
 *   Null-terminated Bech32 or Bech32m string.
 *
 * @return BECH32_ENCODING_BECH32 or BECH32_ENCODING_BECH32M, or BECH32_ENCODING_NONE if the
 * string is invalid.
 */
bech32_encoding bech32_decode(char *hrp, uint8_t *data, size_t *data_len, const char *input);
