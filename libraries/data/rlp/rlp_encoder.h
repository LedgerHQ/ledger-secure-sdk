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
 * @file rlp_encoder.h
 * @brief Encoding of RLP strings, integers and list headers.
 *
 * An RLP list is its header followed by the encoding of its items: write the items first to know
 * the length of the payload, then the header with rlp_encode_list_header(). Lengths up to 2^32 - 1
 * are supported, as by the reading functions.
 *
 * The functions return the number of bytes written, or -1 if the output buffer is too small or a
 * parameter is invalid. Nothing is written on failure.
 */

/** Number of bytes of the encoding of a string of bytes, 0 if it is too long to be encoded. */
size_t rlp_bytes_encoded_len(const uint8_t *data, size_t len);

/** Number of bytes of the header of a list whose payload has this length, 0 if it is too long. */
size_t rlp_list_header_len(size_t payload_len);

/** Encode a string of bytes. The input may overlap the output. */
int rlp_encode_bytes(const uint8_t *data, size_t len, uint8_t *out, size_t out_len);

/** Encode an unsigned integer: its shortest big-endian form, the empty string for zero. */
int rlp_encode_uint64(uint64_t value, uint8_t *out, size_t out_len);

/**
 * Encode an unsigned integer given as big-endian bytes. Leading zero bytes are dropped, and a value
 * of zero, or no byte at all, is the empty string.
 */
int rlp_encode_uint(const uint8_t *be, size_t len, uint8_t *out, size_t out_len);

/** Write the header of a list whose payload has this length. */
int rlp_encode_list_header(size_t payload_len, uint8_t *out, size_t out_len);
