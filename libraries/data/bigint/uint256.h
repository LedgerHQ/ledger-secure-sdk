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

#include "uint128.h"

/**
 * @file uint256.h
 * @brief 256-bit unsigned integer arithmetic (unsigned, with a signed formatting helper).
 *
 * Operations take pointers to the operands and to the result, which may alias an operand. They do
 * not depend on the target: no 64-bit multiplication or division is used.
 */

/** Size in bytes of a uint256_t. */
#define UINT256_LENGTH 32

typedef struct uint256_t {
    uint128_t elements[2];  ///< Upper 128 bits first.
} uint256_t;

/** Read a big-endian value of 32 bytes. */
void readu256BE(const uint8_t *buffer, uint256_t *target);

/** Read a big-endian value of 1 to 32 bytes, right-aligned. Returns false on invalid parameters. */
bool convertUint256BE(const uint8_t *data, uint32_t length, uint256_t *target);

/** Whether the number is zero. */
bool zero256(const uint256_t *number);

/** target = number. */
void copy256(uint256_t *target, const uint256_t *number);

/** target = 0. */
void clear256(uint256_t *target);

/** target = number << value. The result is zero if @p value is at least 256. */
void shiftl256(const uint256_t *number, uint32_t value, uint256_t *target);

/** target = number >> value. The result is zero if @p value is at least 256. */
void shiftr256(const uint256_t *number, uint32_t value, uint256_t *target);

/** Number of significant bits, 0 for zero. */
uint32_t bits256(const uint256_t *number);

/** Whether the two numbers are equal. */
bool equal256(const uint256_t *number1, const uint256_t *number2);

/** Whether number1 is greater than number2. */
bool gt256(const uint256_t *number1, const uint256_t *number2);

/** Whether number1 is greater than or equal to number2. */
bool gte256(const uint256_t *number1, const uint256_t *number2);

/** target = number1 + number2, modulo 2^256. */
void add256(const uint256_t *number1, const uint256_t *number2, uint256_t *target);

/** target = number1 - number2, modulo 2^256. */
void sub256(const uint256_t *number1, const uint256_t *number2, uint256_t *target);

/** target = number1 | number2. */
void or256(const uint256_t *number1, const uint256_t *number2, uint256_t *target);

/** target = number1 * number2. Returns false, leaving @p target untouched, if the product
 * overflows. */
bool mul256(const uint256_t *number1, const uint256_t *number2, uint256_t *target);

/**
 * div = l / r and mod = l % r. Either output may be NULL.
 *
 * @return false, leaving the outputs untouched, if @p r is zero.
 */
bool divmod256(const uint256_t *l, const uint256_t *r, uint256_t *div, uint256_t *mod);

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
bool tostring256(const uint256_t *number, uint32_t base, char *out, uint32_t out_length);

/**
 * Format the number as a two's complement signed integer. Only base 10 prints a sign, the other
 * bases print the unsigned value. Same output rules as tostring256().
 */
bool tostring256_signed(const uint256_t *number, uint32_t base, char *out, uint32_t out_length);
