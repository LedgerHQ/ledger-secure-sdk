/* Absolution dispatcher for uint128/uint256 (arithmetic, formatting, conversion). */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "uint128.h"
#include "uint256.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
    {.cla = 0x00, .ins = 0x02},
    {.cla = 0x00, .ins = 0x03},
    {.cla = 0x00, .ins = 0x04},
    {.cla = 0x00, .ins = 0x05},
};
FUZZ_COMMAND_COUNT();

typedef unsigned __int128 native128_t;

static void *alloc_exact(size_t size)
{
    void *p = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(p != NULL);
    return p;
}

/* Big-endian value of `size` bytes at most, zero-extended on the left. */
static void load256(const uint8_t *data, size_t size, uint256_t *n)
{
    uint8_t buffer[UINT256_LENGTH] = {0};
    size_t  len                    = size > sizeof(buffer) ? sizeof(buffer) : size;

    if (len > 0) {
        memcpy(buffer + sizeof(buffer) - len, data, len);
    }
    readu256BE(buffer, n);
}

/* Big-endian value of a 16-byte buffer. */
static native128_t native_from_buffer(const uint8_t *buffer)
{
    native128_t v = 0;

    for (size_t i = 0; i < 16; i++) {
        v = (v << 8) | buffer[i];
    }
    return v;
}

static native128_t to_native128(const uint128_t *n)
{
    return ((native128_t) n->elements[0] << 64) | n->elements[1];
}

/* Value of a string of digits in the given base, the number being a uint256_t. */
static bool parse256(const char *s, uint32_t base, uint256_t *n)
{
    uint256_t b;
    uint256_t digit;

    clear256(n);
    clear256(&b);
    b.elements[1].elements[1] = base;
    // Canonical form only: at least one digit, no leading zero.
    if ((s[0] == '\0') || ((s[0] == '0') && (s[1] != '\0'))) {
        return false;
    }
    for (; *s != '\0'; s++) {
        char c = *s;
        int  v;

        if ((c >= '0') && (c <= '9')) {
            v = c - '0';
        }
        else if ((c >= 'a') && (c <= 'f')) {
            v = c - 'a' + 10;
        }
        else {
            return false;
        }
        if (v >= (int) base) {
            return false;
        }
        clear256(&digit);
        digit.elements[1].elements[1] = (uint64_t) v;
        if (!mul256(n, &b, n)) {
            return false;
        }
        add256(n, &digit, n);
    }
    return true;
}

/* Reference 256-bit arithmetic on 64-bit words, least significant first. */
typedef struct {
    uint64_t w[4];
} ref256_t;

static void ref_from(const uint256_t *n, ref256_t *r)
{
    r->w[3] = n->elements[0].elements[0];
    r->w[2] = n->elements[0].elements[1];
    r->w[1] = n->elements[1].elements[0];
    r->w[0] = n->elements[1].elements[1];
}

static bool ref_equal(const ref256_t *r, const uint256_t *n)
{
    ref256_t v;

    ref_from(n, &v);
    return memcmp(&v, r, sizeof(v)) == 0;
}

static int ref_cmp(const ref256_t *a, const ref256_t *b)
{
    for (int i = 3; i >= 0; i--) {
        if (a->w[i] != b->w[i]) {
            return (a->w[i] > b->w[i]) ? 1 : -1;
        }
    }
    return 0;
}

static void ref_add(const ref256_t *a, const ref256_t *b, ref256_t *r)
{
    native128_t carry = 0;

    for (int i = 0; i < 4; i++) {
        carry   = (native128_t) a->w[i] + b->w[i] + carry;
        r->w[i] = (uint64_t) carry;
        carry >>= 64;
    }
}

static void ref_sub(const ref256_t *a, const ref256_t *b, ref256_t *r)
{
    uint64_t borrow = 0;

    for (int i = 0; i < 4; i++) {
        native128_t d = (native128_t) a->w[i] - b->w[i] - borrow;

        r->w[i] = (uint64_t) d;
        borrow  = (uint64_t) (d >> 64) & 1;
    }
}

/* Returns false on overflow. */
static bool ref_mul(const ref256_t *a, const ref256_t *b, ref256_t *r)
{
    uint64_t t[8] = {0};

    for (int i = 0; i < 4; i++) {
        native128_t carry = 0;

        for (int j = 0; j < 4; j++) {
            carry    = (native128_t) a->w[i] * b->w[j] + t[i + j] + carry;
            t[i + j] = (uint64_t) carry;
            carry >>= 64;
        }
        t[i + 4] = (uint64_t) carry;
    }
    memcpy(r->w, t, sizeof(r->w));
    return (t[4] | t[5] | t[6] | t[7]) == 0;
}

static void ref_shl(const ref256_t *a, uint32_t s, ref256_t *r)
{
    ref256_t v = {0};

    for (int i = 3; (s < 256) && (i >= 0); i--) {
        int      src  = i - (int) (s / 64);
        uint32_t bits = s % 64;

        if (src >= 0) {
            v.w[i] = a->w[src] << bits;
            if ((bits != 0) && (src >= 1)) {
                v.w[i] |= a->w[src - 1] >> (64 - bits);
            }
        }
    }
    *r = v;
}

static void ref_shr(const ref256_t *a, uint32_t s, ref256_t *r)
{
    ref256_t v = {0};

    for (int i = 0; (s < 256) && (i < 4); i++) {
        int      src  = i + (int) (s / 64);
        uint32_t bits = s % 64;

        if (src <= 3) {
            v.w[i] = a->w[src] >> bits;
            if ((bits != 0) && (src <= 2)) {
                v.w[i] |= a->w[src + 1] << (64 - bits);
            }
        }
    }
    *r = v;
}

/* Restoring division, one bit at a time; b is not zero. */
static void ref_divmod(const ref256_t *a, const ref256_t *b, ref256_t *q, ref256_t *m)
{
    ref256_t quot = {0};
    ref256_t rem  = {0};

    for (int bit = 255; bit >= 0; bit--) {
        bool out = (rem.w[3] >> 63) != 0;

        ref_shl(&rem, 1, &rem);
        rem.w[0] |= (a->w[bit / 64] >> (bit % 64)) & 1;
        if (out || (ref_cmp(&rem, b) >= 0)) {
            ref_sub(&rem, b, &rem);
            quot.w[bit / 64] |= (uint64_t) 1 << (bit % 64);
        }
    }
    *q = quot;
    *m = rem;
}

/* The 256-bit operations agree with the reference implementation above. */
static void check_reference256(const uint8_t *data, size_t size, uint8_t param)
{
    uint256_t a, b, r, q;
    ref256_t  ra, rb, rr, rq;

    load256(data, size > 32 ? 32 : size, &a);
    load256(data + (size > 32 ? 32 : size), size > 32 ? size - 32 : 0, &b);
    ref_from(&a, &ra);
    ref_from(&b, &rb);

    add256(&a, &b, &r);
    ref_add(&ra, &rb, &rr);
    FUZZ_CHECK(ref_equal(&rr, &r));

    sub256(&a, &b, &r);
    ref_sub(&ra, &rb, &rr);
    FUZZ_CHECK(ref_equal(&rr, &r));

    bool ok = ref_mul(&ra, &rb, &rr);
    FUZZ_CHECK(mul256(&a, &b, &r) == ok);
    if (ok) {
        FUZZ_CHECK(ref_equal(&rr, &r));
    }

    if (!zero256(&b)) {
        FUZZ_CHECK(divmod256(&a, &b, &q, &r));
        ref_divmod(&ra, &rb, &rq, &rr);
        FUZZ_CHECK(ref_equal(&rq, &q));
        FUZZ_CHECK(ref_equal(&rr, &r));
    }

    FUZZ_CHECK(gt256(&a, &b) == (ref_cmp(&ra, &rb) > 0));
    FUZZ_CHECK(equal256(&a, &b) == (ref_cmp(&ra, &rb) == 0));

    uint32_t s = param + ((size > 64) ? data[64] : 0);
    shiftl256(&a, s, &r);
    ref_shl(&ra, s, &rr);
    FUZZ_CHECK(ref_equal(&rr, &r));
    shiftr256(&a, s, &r);
    ref_shr(&ra, s, &rr);
    FUZZ_CHECK(ref_equal(&rr, &r));
}

/* Identities between the operations, which must hold whatever the operands. */
static void check_identities256(const uint8_t *data, size_t size, uint8_t param)
{
    uint256_t a, b, sum, back, product, q, r, check;

    load256(data, size > 32 ? 32 : size, &a);
    load256(data + (size > 32 ? 32 : size), size > 32 ? size - 32 : 0, &b);

    add256(&a, &b, &sum);
    sub256(&sum, &b, &back);
    FUZZ_CHECK(equal256(&back, &a));
    FUZZ_CHECK(equal256(&a, &a) && gte256(&a, &a) && !gt256(&a, &a));
    FUZZ_CHECK(gt256(&a, &b) == (!gte256(&b, &a)));
    FUZZ_CHECK(gte256(&a, &b) == (gt256(&a, &b) || equal256(&a, &b)));
    FUZZ_CHECK(zero256(&a) == (bits256(&a) == 0));
    FUZZ_CHECK(bits256(&a) <= 256);

    if (!zero256(&b)) {
        FUZZ_CHECK(divmod256(&a, &b, &q, &r));
        FUZZ_CHECK(!gte256(&r, &b));
        FUZZ_CHECK(mul256(&q, &b, &product));
        add256(&product, &r, &check);
        FUZZ_CHECK(equal256(&check, &a));
    }
    else {
        FUZZ_CHECK(!divmod256(&a, &b, &q, &r));
    }

    if (mul256(&a, &b, &product)) {
        if (!zero256(&a)) {
            FUZZ_CHECK(divmod256(&product, &a, &q, &r));
            FUZZ_CHECK(equal256(&q, &b) && zero256(&r));
        }
    }

    uint32_t s = param;
    if (bits256(&a) + s <= 256) {
        shiftl256(&a, s, &product);
        shiftr256(&product, s, &check);
        FUZZ_CHECK(equal256(&check, &a));
    }
    shiftr256(&a, s, &q);
    FUZZ_CHECK(!gt256(&q, &a));
    shiftl256(&a, s + 256, &q);
    FUZZ_CHECK(zero256(&q));
}

/* What is formatted parses back to the same value, in any buffer size. */
static void check_format256(const uint8_t *data, size_t size, uint8_t param)
{
    uint256_t a;
    uint32_t  base = 2 + (param % 15);

    load256(data, size > 32 ? 32 : size, &a);
    uint32_t out_len = (size > 32) ? (uint32_t) (data[32] % 300) : 200;
    char    *out     = alloc_exact(out_len);

    if (tostring256(&a, base, out, out_len)) {
        FUZZ_CHECK(strlen(out) < out_len);
        uint256_t parsed;
        FUZZ_CHECK(parse256(out, base, &parsed));
        FUZZ_CHECK(equal256(&parsed, &a));
    }
    else if (out_len > 3) {
        FUZZ_CHECK(strcmp(out, "...") == 0);
    }
    else if (out_len > 0) {
        FUZZ_CHECK(out[0] == '\0');
    }

    if (tostring256_signed(&a, 10, out, out_len)) {
        FUZZ_CHECK(strlen(out) < out_len);
        uint256_t parsed;
        bool      negative = (out[0] == '-');

        FUZZ_CHECK(parse256(out + (negative ? 1 : 0), 10, &parsed));
        if (negative) {
            uint256_t zero;
            clear256(&zero);
            sub256(&zero, &parsed, &parsed);
        }
        FUZZ_CHECK(equal256(&parsed, &a));
    }
    else if (out_len > 3) {
        FUZZ_CHECK(strcmp(out, "...") == 0);
    }
    else if (out_len > 0) {
        FUZZ_CHECK(out[0] == '\0');
    }
    free(out);
}

/* The 128-bit operations agree with the compiler's own 128-bit integers. */
static void check_native128(const uint8_t *data, size_t size, uint8_t param)
{
    uint128_t a, b, r, q;
    uint8_t   buf_a[16] = {0};
    uint8_t   buf_b[16] = {0};
    size_t    len_a     = size > 16 ? 16 : size;
    size_t    len_b     = size > 16 ? (size - 16 > 16 ? 16 : size - 16) : 0;

    memcpy(buf_a, data, len_a);
    if (len_b > 0) {
        memcpy(buf_b, data + len_a, len_b);
    }
    readu128BE(buf_a, &a);
    readu128BE(buf_b, &b);

    native128_t na = native_from_buffer(buf_a);
    native128_t nb = native_from_buffer(buf_b);
    FUZZ_CHECK(to_native128(&a) == na);
    FUZZ_CHECK(to_native128(&b) == nb);

    add128(&a, &b, &r);
    FUZZ_CHECK(to_native128(&r) == (native128_t) (na + nb));
    sub128(&a, &b, &r);
    FUZZ_CHECK(to_native128(&r) == (native128_t) (na - nb));

    native128_t prod;
    bool        overflow = __builtin_mul_overflow(na, nb, &prod);
    FUZZ_CHECK(mul128(&a, &b, &r) == !overflow);
    if (!overflow) {
        FUZZ_CHECK(to_native128(&r) == prod);
    }

    if (nb != 0) {
        FUZZ_CHECK(divmod128(&a, &b, &q, &r));
        FUZZ_CHECK(to_native128(&q) == na / nb);
        FUZZ_CHECK(to_native128(&r) == na % nb);
    }
    else {
        FUZZ_CHECK(!divmod128(&a, &b, &q, &r));
    }

    uint32_t s = param;
    shiftl128(&a, s, &r);
    FUZZ_CHECK(to_native128(&r) == (s >= 128 ? 0 : (native128_t) (na << s)));
    shiftr128(&a, s, &r);
    FUZZ_CHECK(to_native128(&r) == (s >= 128 ? 0 : (native128_t) (na >> s)));

    FUZZ_CHECK(gt128(&a, &b) == (na > nb));
    FUZZ_CHECK(gte128(&a, &b) == (na >= nb));
    FUZZ_CHECK(equal128(&a, &b) == (na == nb));
    FUZZ_CHECK(zero128(&a) == (na == 0));

    uint32_t bits = 0;
    for (native128_t v = na; v != 0; v >>= 1) {
        bits++;
    }
    FUZZ_CHECK(bits128(&a) == bits);

    char   out[130];
    char   native[130];
    size_t n = 0;
    for (native128_t v = na;; v /= 10) {
        native[n++] = (char) ('0' + (int) (v % 10));
        if (v < 10) {
            break;
        }
    }
    for (size_t i = 0; i < n / 2; i++) {
        char t            = native[i];
        native[i]         = native[n - 1 - i];
        native[n - 1 - i] = t;
    }
    native[n] = '\0';
    FUZZ_CHECK(tostring128(&a, 10, out, sizeof(out)));
    FUZZ_CHECK(strcmp(out, native) == 0);
}

/* A big-endian value of any length is accepted if it is 1 to 32 bytes long. */
static void check_convert(const uint8_t *data, size_t size, uint8_t param)
{
    uint32_t  length = param % 40;
    uint8_t  *copy   = alloc_exact(length);
    uint256_t n;
    uint128_t n128;

    for (uint32_t i = 0; i < length; i++) {
        copy[i] = (i < size) ? data[i] : (uint8_t) i;
    }

    bool ok = convertUint256BE(copy, length, &n);
    FUZZ_CHECK(ok == (length >= 1 && length <= 32));
    if (ok) {
        /* The value is right-aligned. */
        uint256_t expected;
        load256(copy, length, &expected);
        FUZZ_CHECK(equal256(&n, &expected));
    }
    ok = convertUint128BE(copy, length, &n128);
    FUZZ_CHECK(ok == (length >= 1 && length <= 16));
    if (ok) {
        uint8_t buffer[16] = {0};

        memcpy(buffer + sizeof(buffer) - length, copy, length);
        FUZZ_CHECK(to_native128(&n128) == native_from_buffer(buffer));
    }
    free(copy);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 2) {
        return;
    }

    uint8_t        mode        = fuzz_tail_ptr[0] % 5;
    uint8_t        param       = fuzz_tail_ptr[1];
    const uint8_t *payload     = fuzz_tail_ptr + 2;
    size_t         payload_len = fuzz_tail_len - 2;

    switch (mode) {
        case 0:
            check_identities256(payload, payload_len, param);
            break;
        case 1:
            check_format256(payload, payload_len, param);
            break;
        case 2:
            check_native128(payload, payload_len, param);
            break;
        case 3:
            check_convert(payload, payload_len, param);
            break;
        case 4:
            check_reference256(payload, payload_len, param);
            break;
    }
}
