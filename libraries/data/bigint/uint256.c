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
#include <string.h>  // memcpy

#include "uint256.h"
#include "uint_limbs.h"

#define LIMBS 16

static const char digits[] = "0123456789abcdef";

/* Limbs, least significant first, of the four 64-bit words, the upper one being the first. */
static void to_limbs(const uint256_t *n, uint_limb_t *l)
{
    for (size_t h = 0; h < 2; h++) {
        for (size_t w = 0; w < 2; w++) {
            uint64_t word = n->elements[1 - h].elements[1 - w];

            for (size_t i = 0; i < 4; i++) {
                l[8 * h + 4 * w + i] = (uint_limb_t) (word >> (16 * i));
            }
        }
    }
}

static void from_limbs(const uint_limb_t *l, uint256_t *n)
{
    for (size_t h = 0; h < 2; h++) {
        for (size_t w = 0; w < 2; w++) {
            uint64_t word = 0;

            for (size_t i = 4; i-- > 0;) {
                word = (word << 16) | l[8 * h + 4 * w + i];
            }
            n->elements[1 - h].elements[1 - w] = word;
        }
    }
}

void readu256BE(const uint8_t *buffer, uint256_t *target)
{
    uint_limb_t limbs[LIMBS];

    for (size_t i = 0; i < LIMBS; i++) {
        limbs[i] = (uint_limb_t) (buffer[32 - 1 - 2 * i] | (buffer[32 - 2 - 2 * i] << 8));
    }
    from_limbs(limbs, target);
}

bool convertUint256BE(const uint8_t *data, uint32_t length, uint256_t *target)
{
    uint_limb_t limbs[LIMBS] = {0};

    if ((data == NULL) || (target == NULL) || (length == 0) || (length > 32)) {
        return false;
    }
    for (uint32_t i = 0; i < length; i++) {
        limbs[i / 2] |= (uint_limb_t) (data[length - 1 - i] << (8 * (i % 2)));
    }
    from_limbs(limbs, target);
    return true;
}

bool zero256(const uint256_t *number)
{
    uint_limb_t limbs[LIMBS];

    to_limbs(number, limbs);
    return uint_limbs_is_zero(limbs, LIMBS);
}

void copy256(uint256_t *target, const uint256_t *number)
{
    *target = *number;
}

void clear256(uint256_t *target)
{
    memset(target, 0, sizeof(*target));
}

void shiftl256(const uint256_t *number, uint32_t value, uint256_t *target)
{
    uint_limb_t limbs[LIMBS];

    to_limbs(number, limbs);
    uint_limbs_shl(limbs, limbs, value, LIMBS);
    from_limbs(limbs, target);
}

void shiftr256(const uint256_t *number, uint32_t value, uint256_t *target)
{
    uint_limb_t limbs[LIMBS];

    to_limbs(number, limbs);
    uint_limbs_shr(limbs, limbs, value, LIMBS);
    from_limbs(limbs, target);
}

uint32_t bits256(const uint256_t *number)
{
    uint_limb_t limbs[LIMBS];

    to_limbs(number, limbs);
    return uint_limbs_bits(limbs, LIMBS);
}

static int compare(const uint256_t *number1, const uint256_t *number2)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];

    to_limbs(number1, a);
    to_limbs(number2, b);
    return uint_limbs_cmp(a, b, LIMBS);
}

bool equal256(const uint256_t *number1, const uint256_t *number2)
{
    return compare(number1, number2) == 0;
}

bool gt256(const uint256_t *number1, const uint256_t *number2)
{
    return compare(number1, number2) > 0;
}

bool gte256(const uint256_t *number1, const uint256_t *number2)
{
    return compare(number1, number2) >= 0;
}

void add256(const uint256_t *number1, const uint256_t *number2, uint256_t *target)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];

    to_limbs(number1, a);
    to_limbs(number2, b);
    uint_limbs_add(a, a, b, LIMBS);
    from_limbs(a, target);
}

void sub256(const uint256_t *number1, const uint256_t *number2, uint256_t *target)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];

    to_limbs(number1, a);
    to_limbs(number2, b);
    uint_limbs_sub(a, a, b, LIMBS);
    from_limbs(a, target);
}

void or256(const uint256_t *number1, const uint256_t *number2, uint256_t *target)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];

    to_limbs(number1, a);
    to_limbs(number2, b);
    for (size_t i = 0; i < LIMBS; i++) {
        a[i] |= b[i];
    }
    from_limbs(a, target);
}

bool mul256(const uint256_t *number1, const uint256_t *number2, uint256_t *target)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];

    to_limbs(number1, a);
    to_limbs(number2, b);
    if (!uint_limbs_mul(a, a, b, LIMBS)) {
        return false;
    }
    from_limbs(a, target);
    return true;
}

bool divmod256(const uint256_t *l, const uint256_t *r, uint256_t *div, uint256_t *mod)
{
    uint_limb_t a[LIMBS];
    uint_limb_t b[LIMBS];
    uint_limb_t q[LIMBS];
    uint_limb_t m[LIMBS];

    to_limbs(l, a);
    to_limbs(r, b);
    if (!uint_limbs_divmod(q, m, a, b, LIMBS)) {
        return false;
    }
    if (div != NULL) {
        from_limbs(q, div);
    }
    if (mod != NULL) {
        from_limbs(m, mod);
    }
    return true;
}

/* Output of a buffer too small: "..." if it fits, an empty string otherwise. */
static void write_truncated(char *out, uint32_t out_length)
{
    if (out_length > 3) {
        memcpy(out, "...", 4);
    }
    else {
        out[0] = '\0';
    }
}

/* Write the digits of the value, destroying it. */
static bool format_limbs(uint_limb_t *limbs, uint32_t base, char *out, uint32_t out_length)
{
    uint32_t offset = 0;

    if ((out == NULL) || (out_length == 0)) {
        return false;
    }
    if ((base < 2) || (base > 16)) {
        out[0] = '\0';
        return false;
    }

    do {
        out[offset++] = digits[uint_limbs_divmod_small(limbs, (uint16_t) base, LIMBS)];
    } while (!uint_limbs_is_zero(limbs, LIMBS) && (offset < out_length));

    // No room left for the terminator.
    if (offset == out_length) {
        write_truncated(out, out_length);
        return false;
    }

    out[offset] = '\0';
    for (uint32_t i = 0; i < offset / 2; i++) {
        char tmp            = out[i];
        out[i]              = out[offset - 1 - i];
        out[offset - 1 - i] = tmp;
    }
    return true;
}

bool tostring256(const uint256_t *number, uint32_t base, char *out, uint32_t out_length)
{
    uint_limb_t limbs[LIMBS];

    to_limbs(number, limbs);
    return format_limbs(limbs, base, out, out_length);
}

bool tostring256_signed(const uint256_t *number, uint32_t base, char *out, uint32_t out_length)
{
    uint_limb_t limbs[LIMBS];

    if ((out == NULL) || (out_length == 0)) {
        return false;
    }

    to_limbs(number, limbs);
    // Negative values only make sense in base 10.
    if ((base == 10) && ((limbs[LIMBS - 1] & 0x8000) != 0)) {
        uint_limb_t zero[LIMBS] = {0};

        if (out_length < 2) {
            write_truncated(out, out_length);
            return false;
        }
        uint_limbs_sub(limbs, zero, limbs, LIMBS);
        out[0] = '-';
        if (!format_limbs(limbs, base, out + 1, out_length - 1)) {
            write_truncated(out, out_length);
            return false;
        }
        return true;
    }
    return format_limbs(limbs, base, out, out_length);
}
