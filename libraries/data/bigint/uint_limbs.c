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

#include <string.h>  // memcpy, memset

#include "uint_limbs.h"

#define LIMB_BITS 16

bool uint_limbs_is_zero(const uint_limb_t *a, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (a[i] != 0) {
            return false;
        }
    }
    return true;
}

int uint_limbs_cmp(const uint_limb_t *a, const uint_limb_t *b, size_t n)
{
    for (size_t i = n; i-- > 0;) {
        if (a[i] != b[i]) {
            return (a[i] > b[i]) ? 1 : -1;
        }
    }
    return 0;
}

void uint_limbs_add(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n)
{
    uint32_t carry = 0;

    for (size_t i = 0; i < n; i++) {
        uint32_t t = (uint32_t) a[i] + b[i] + carry;
        r[i]       = (uint_limb_t) t;
        carry      = t >> LIMB_BITS;
    }
}

void uint_limbs_sub(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n)
{
    uint32_t borrow = 0;

    for (size_t i = 0; i < n; i++) {
        uint32_t t = (uint32_t) a[i] - b[i] - borrow;
        r[i]       = (uint_limb_t) t;
        borrow     = (t >> 31) & 1;
    }
}

void uint_limbs_shl(uint_limb_t *r, const uint_limb_t *a, uint32_t shift, size_t n)
{
    if (shift >= (uint32_t) (n * LIMB_BITS)) {
        memset(r, 0, n * sizeof(*r));
        return;
    }

    size_t   limbs = shift / LIMB_BITS;
    uint32_t bits  = shift % LIMB_BITS;

    // From the most significant limb down, so that the result may alias the operand.
    for (size_t i = n; i-- > 0;) {
        uint32_t high = (i >= limbs) ? a[i - limbs] : 0;
        uint32_t low  = (i > limbs) ? a[i - limbs - 1] : 0;

        r[i] = (bits == 0) ? (uint_limb_t) high
                           : (uint_limb_t) ((high << bits) | (low >> (LIMB_BITS - bits)));
    }
}

void uint_limbs_shr(uint_limb_t *r, const uint_limb_t *a, uint32_t shift, size_t n)
{
    if (shift >= (uint32_t) (n * LIMB_BITS)) {
        memset(r, 0, n * sizeof(*r));
        return;
    }

    size_t   limbs = shift / LIMB_BITS;
    uint32_t bits  = shift % LIMB_BITS;

    // From the least significant limb up, so that the result may alias the operand.
    for (size_t i = 0; i < n; i++) {
        uint32_t low  = (i + limbs < n) ? a[i + limbs] : 0;
        uint32_t high = (i + limbs + 1 < n) ? a[i + limbs + 1] : 0;

        r[i] = (bits == 0) ? (uint_limb_t) low
                           : (uint_limb_t) ((low >> bits) | (high << (LIMB_BITS - bits)));
    }
}

uint32_t uint_limbs_bits(const uint_limb_t *a, size_t n)
{
    for (size_t i = n; i-- > 0;) {
        if (a[i] != 0) {
            uint32_t bits  = 0;
            uint32_t value = a[i];

            while (value != 0) {
                bits++;
                value >>= 1;
            }
            return (uint32_t) (i * LIMB_BITS) + bits;
        }
    }
    return 0;
}

bool uint_limbs_mul(uint_limb_t *r, const uint_limb_t *a, const uint_limb_t *b, size_t n)
{
    uint_limb_t product[2 * UINT_LIMBS_MAX] = {0};

    for (size_t i = 0; i < n; i++) {
        uint32_t carry = 0;

        for (size_t j = 0; j < n; j++) {
            // At most 0xFFFF * 0xFFFF + 0xFFFF + 0xFFFF, which fits in 32 bits.
            uint32_t t = (uint32_t) a[i] * b[j] + product[i + j] + carry;

            product[i + j] = (uint_limb_t) t;
            carry          = t >> LIMB_BITS;
        }
        product[i + n] = (uint_limb_t) carry;
    }

    if (!uint_limbs_is_zero(product + n, n)) {
        return false;
    }
    memcpy(r, product, n * sizeof(*r));
    return true;
}

bool uint_limbs_divmod(uint_limb_t       *q,
                       uint_limb_t       *rem,
                       const uint_limb_t *a,
                       const uint_limb_t *b,
                       size_t             n)
{
    uint_limb_t quotient[UINT_LIMBS_MAX] = {0};
    uint_limb_t reminder[UINT_LIMBS_MAX] = {0};

    if (uint_limbs_is_zero(b, n)) {
        return false;
    }

    // Binary long division, from the most significant bit of the dividend. After k bits the
    // remainder is below 2^k, so shifting it left never loses a bit.
    for (uint32_t bit = uint_limbs_bits(a, n); bit-- > 0;) {
        uint_limbs_shl(reminder, reminder, 1, n);
        reminder[0] |= (uint_limb_t) ((a[bit / LIMB_BITS] >> (bit % LIMB_BITS)) & 1);

        if (uint_limbs_cmp(reminder, b, n) >= 0) {
            uint_limbs_sub(reminder, reminder, b, n);
            quotient[bit / LIMB_BITS] |= (uint_limb_t) (1u << (bit % LIMB_BITS));
        }
    }

    if (q != NULL) {
        memcpy(q, quotient, n * sizeof(*q));
    }
    if (rem != NULL) {
        memcpy(rem, reminder, n * sizeof(*rem));
    }
    return true;
}

uint32_t uint_limbs_divmod_small(uint_limb_t *a, uint16_t d, size_t n)
{
    uint32_t rem = 0;

    for (size_t i = n; i-- > 0;) {
        // rem < d <= 0xFFFF, so this fits in 32 bits.
        uint32_t cur = (rem << LIMB_BITS) | a[i];

        a[i] = (uint_limb_t) (cur / d);
        rem  = cur % d;
    }
    return rem;
}
