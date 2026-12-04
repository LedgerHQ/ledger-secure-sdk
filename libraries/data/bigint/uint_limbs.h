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
 * @file uint_limbs.h
 * @brief Fixed-size unsigned integers as little-endian arrays of 16-bit limbs.
 *
 * Internal helpers of uint128 and uint256. A limb holds 16 bits, so every intermediate result fits
 * in 32 bits and no 64-bit multiplication or division is needed.
 *
 * Unless stated otherwise, the result may alias the operands.
 */

/** Maximum number of limbs (256 bits). */
#define UINT_LIMBS_MAX 16

typedef uint16_t uint_limb_t;

/** Whether the @p n limbs of @p a are all zero. */
bool uint_limbs_is_zero(const uint_limb_t *a, size_t n);

/** Compare @p a and @p b: -1 if a < b, 0 if equal, 1 if a > b. */
int uint_limbs_cmp(const uint_limb_t *a, const uint_limb_t *b, size_t n);

/** r = a + b, modulo 2^(16 * n). */
void uint_limbs_add(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n);

/** r = a - b, modulo 2^(16 * n). */
void uint_limbs_sub(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n);

/** r = a << shift, the result being zero if @p shift is at least 16 * n. */
void uint_limbs_shl(uint_limb_t *r, const uint_limb_t *a, uint32_t shift, size_t n);

/** r = a >> shift, the result being zero if @p shift is at least 16 * n. */
void uint_limbs_shr(uint_limb_t *r, const uint_limb_t *a, uint32_t shift, size_t n);

/** Number of significant bits of @p a, 0 for zero. */
uint32_t uint_limbs_bits(const uint_limb_t *a, size_t n);

/**
 * r = a * b.
 *
 * @return false, leaving @p r untouched, if the product does not fit in @p n limbs.
 */
bool uint_limbs_mul(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n);

/**
 * q = a / b and rem = a % b. Either output may be NULL.
 *
 * @return false, leaving the outputs untouched, if @p b is zero.
 */
bool uint_limbs_divmod(uint_limb_t       *q,
                       uint_limb_t       *rem,
                       const uint_limb_t *a,
                       const uint_limb_t *b,
                       size_t             n);

/**
 * a = a / d, in place, for a non-zero divisor of at most 16 bits.
 *
 * @return the remainder.
 */
uint32_t uint_limbs_divmod_small(uint_limb_t *a, uint16_t d, size_t n);
