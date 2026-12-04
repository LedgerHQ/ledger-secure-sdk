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
#include <stdint.h>   // uint*_t

/**
 * @file uint128.h
 * @brief 128-bit unsigned integer arithmetic (unsigned, with a signed formatting helper).
 *
 * Operations take pointers to the operands and to the result, which may alias an operand. They do
 * not depend on the target: no 64-bit multiplication or division is used.
 */

/** Size in bytes of a uint128_t. */
#define UINT128_LENGTH 16

typedef struct uint128_t {
    uint64_t elements[2];  ///< Upper 64 bits first.
} uint128_t;

/** Read a big-endian value of 16 bytes. */
void readu128BE(const uint8_t *buffer, uint128_t *target);

/** Read a big-endian value of 1 to 16 bytes, right-aligned. Returns false on invalid parameters. */
bool convertUint128BE(const uint8_t *data, uint32_t length, uint128_t *target);

/** Whether the number is zero. */
bool zero128(const uint128_t *number);

/** target = number. */
void copy128(uint128_t *target, const uint128_t *number);

/** target = 0. */
void clear128(uint128_t *target);

/** target = number << value. The result is zero if @p value is at least 128. */
void shiftl128(const uint128_t *number, uint32_t value, uint128_t *target);

/** target = number >> value. The result is zero if @p value is at least 128. */
void shiftr128(const uint128_t *number, uint32_t value, uint128_t *target);

/** Number of significant bits, 0 for zero. */
uint32_t bits128(const uint128_t *number);

/** Whether the two numbers are equal. */
bool equal128(const uint128_t *number1, const uint128_t *number2);

/** Whether number1 is greater than number2. */
bool gt128(const uint128_t *number1, const uint128_t *number2);

/** Whether number1 is greater than or equal to number2. */
bool gte128(const uint128_t *number1, const uint128_t *number2);

/** target = number1 + number2, modulo 2^128. */
void add128(const uint128_t *number1, const uint128_t *number2, uint128_t *target);

/** target = number1 - number2, modulo 2^128. */
void sub128(const uint128_t *number1, const uint128_t *number2, uint128_t *target);

/** target = number1 | number2. */
void or128(const uint128_t *number1, const uint128_t *number2, uint128_t *target);

/** target = number1 * number2. Returns false, leaving @p target untouched, if the product
 * overflows. */
bool mul128(const uint128_t *number1, const uint128_t *number2, uint128_t *target);

/**
 * div = l / r and mod = l % r. Either output may be NULL.
 *
 * @return false, leaving the outputs untouched, if @p r is zero.
 */
bool divmod128(const uint128_t *l, const uint128_t *r, uint128_t *div, uint128_t *mod);

/**
 * Format the number in a base from 2 to 16, with lowercase digits.
 *
 * @param[in]  number
 *   Number to format.
 * @param[in]  base
 *   Base from 2 to 16.
 * @param[out] out
 *   Output buffer, null-terminated on success. If it is too small it receives "..." (or an empty
 *   string if it has fewer than 4 bytes).
 * @param[in]  out_length
 *   Size of the output buffer, terminator included.
 *
 * @return true on success, false on invalid parameters or if the buffer is too small.
 */
bool tostring128(const uint128_t *number, uint32_t base, char *out, uint32_t out_length);

/**
 * Format the number as a two's complement signed integer. Only base 10 prints a sign, the other
 * bases print the unsigned value. Same output rules as tostring128().
 */
bool tostring128_signed(const uint128_t *number, uint32_t base, char *out, uint32_t out_length);
