#pragma once
/**
 * @file fuzz_cursor.h
 * @brief Sequential reader over a fuzzer input.
 *
 * Harnesses draw structure through these helpers so that a short input yields
 * short fields instead of falling off a size threshold, and so every byte a
 * harness consumes ends up as a value rather than as framing the fuzzer has to
 * rediscover.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t *ptr;
    size_t         left;
} fuzz_cursor_t;

/** @brief Next byte, or 0 once the input is exhausted. */
static inline uint8_t fuzz_take_u8(fuzz_cursor_t *cur)
{
    if (cur->left == 0) {
        return 0;
    }
    cur->left--;
    return *(cur->ptr++);
}

/** @brief Little-endian 16-bit value; missing bytes read as 0. */
static inline uint16_t fuzz_take_u16(fuzz_cursor_t *cur)
{
    uint16_t lo = fuzz_take_u8(cur);
    return (uint16_t) (lo | ((uint16_t) fuzz_take_u8(cur) << 8));
}

/** @brief Copies @p want bytes into @p dst, zero-filling what the input cannot cover. */
static inline size_t fuzz_take_bytes(fuzz_cursor_t *cur, uint8_t *dst, size_t want)
{
    size_t got = (want < cur->left) ? want : cur->left;

    if (got > 0) {
        memcpy(dst, cur->ptr, got);
        cur->ptr += got;
        cur->left -= got;
    }
    if (want > got) {
        memset(dst + got, 0, want - got);
    }
    return got;
}

/** @brief Draws a length in [0, cap] then fills that many bytes of @p dst. */
static inline uint8_t fuzz_take_sized(fuzz_cursor_t *cur, uint8_t *dst, uint8_t cap)
{
    uint8_t len = (uint8_t) (fuzz_take_u8(cur) % (cap + 1));

    fuzz_take_bytes(cur, dst, len);
    return len;
}

/**
 * @brief @p len bytes of the input, without copying.
 *
 * Clamps @p len to what remains. NULL when the slice is empty.
 */
static inline const uint8_t *fuzz_take_span(fuzz_cursor_t *cur, size_t *len)
{
    if (*len > cur->left) {
        *len = cur->left;
    }
    if (*len == 0) {
        return NULL;
    }
    const uint8_t *span = cur->ptr;
    cur->ptr += *len;
    cur->left -= *len;
    return span;
}

/** @brief Length-prefixed (one byte) slice of the input, without copying. */
static inline const uint8_t *fuzz_take_slice(fuzz_cursor_t *cur, uint8_t *len_out)
{
    size_t         len   = fuzz_take_u8(cur);
    const uint8_t *slice = fuzz_take_span(cur, &len);
    *len_out             = (uint8_t) len;
    return slice;
}
