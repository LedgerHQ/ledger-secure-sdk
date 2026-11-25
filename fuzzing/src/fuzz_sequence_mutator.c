/**
 * @file fuzz_sequence_mutator.c
 * @brief Step-aware LibFuzzer mutator for sequence inputs (libFuzzer only).
 *
 * Generic byte mutation of a session input mostly breaks its framing: one
 * inserted byte shifts every later step. These operators edit one step at a
 * time and rewrite its length field, so the rest of the session survives:
 *
 * - fuzz_mutate_steps():     drop, duplicate, swap or insert a whole step
 * - fuzz_mutate_step_body(): mutate one body, TLV-aware when the command
 *                            declares a grammar in the manifest
 * - fuzz_mutate_step_head(): another command or P1/P2 for one step
 * - fuzz_mutate_env():       flip one environment bit (see fuzz_env.h)
 *
 * A share of plain LLVMFuzzerMutate() calls is kept on purpose: it is what
 * produces malformed framing and raw-lane surprises.
 */

#include <stdlib.h>

#include "fuzz_mutator.h"
#include "fuzz_sequence.h"

/* Dice (seed % 100) thresholds. */
#define MUT_PREFIX 8
#define MUT_ENV    16
#define MUT_STEPS  32
#define MUT_HEAD   42
#define MUT_BODY   75

typedef struct {
    size_t       off;  ///< Offset of the step in the harness input.
    fuzz_frame_t f;
} step_pos_t;

static size_t steps_offset(void)
{
    return FUZZ_ENV_LEN + fuzz_app_header_len;
}

static size_t index_steps(const uint8_t *in, size_t size, step_pos_t *out)
{
    size_t n   = 0;
    size_t off = steps_offset();
    while (off < size && n < FUZZ_MAX_STEPS) {
        out[n].off = off;
        off += fuzz_frame_step(in + off, size - off, &out[n].f);
        n++;
    }
    return n;
}

static void write_len(uint8_t *in, const step_pos_t *s, size_t len)
{
    in[s->off + s->f.len_off] = (uint8_t) (len & 0xFF);
    if (s->f.len_bytes == 2) {
        in[s->off + s->f.len_off + 1] = (uint8_t) (len >> 8);
    }
}

/** @brief Replace @p old_len bytes at @p at with @p new_len bytes of @p src. */
static size_t splice(uint8_t       *in,
                     size_t         size,
                     size_t         at,
                     size_t         old_len,
                     const uint8_t *src,
                     size_t         new_len)
{
    memmove(in + at + new_len, in + at + old_len, size - at - old_len);
    if (new_len > 0) {
        memcpy(in + at, src, new_len);
    }
    return size - old_len + new_len;
}

static size_t fuzz_mutate_env(uint8_t *in, size_t size, unsigned int r)
{
    switch (r % 5) {
        case 0:
            in[0] ^= 0x01;  // ui_reject
            break;
        case 1:
            in[1] ^= 0x01;  // crypto_fail
            break;
        case 2:
            in[1] ^= 0x02;  // pki_fail
            break;
        case 3:
            in[1] ^= 0x04;  // sign_fail
            break;
        default:
            in[2 + ((r >> 2) & 1)] ^= (uint8_t) (1u << ((r >> 3) % 8));  // one settings bit
            break;
    }
    return size;
}

/** @brief Header of a new step for a random command, with an empty body. */
static size_t new_step_header(uint8_t *hdr, unsigned int r)
{
    if (fuzz_cmd_count == 0) {
        hdr[0] = FUZZ_RAW_LANE_SEL;
        hdr[1] = 0;
        return 2;
    }
    size_t idx = r % fuzz_cmd_count;
    hdr[0]     = (uint8_t) idx;
    hdr[1]     = (uint8_t) (r >> 8);
    hdr[2]     = (uint8_t) (r >> 16);
    hdr[3]     = 0;
    hdr[4]     = 0;
    return (fuzz_cmd_table[idx].max_len > 255) ? 5 : 4;
}

static size_t fuzz_mutate_steps(uint8_t *in, size_t size, size_t max, unsigned int r)
{
    step_pos_t steps[FUZZ_MAX_STEPS];
    size_t     n = index_steps(in, size, steps);
    uint8_t    hdr[5];

    if (n == 0) {
        size_t h = new_step_header(hdr, r >> 2);
        return (size + h <= max) ? splice(in, size, size, 0, hdr, h) : size;
    }

    size_t            k = (r >> 2) % n;
    const step_pos_t *s = &steps[k];

    switch (r % 4) {
        case 0:  // drop
            return splice(in, size, s->off, s->f.total, NULL, 0);
        case 1: {  // duplicate
            if (size + s->f.total > max) {
                return size;
            }
            memmove(
                in + s->off + 2 * s->f.total, in + s->off + s->f.total, size - s->off - s->f.total);
            memcpy(in + s->off + s->f.total, in + s->off, s->f.total);
            return size + s->f.total;
        }
        case 2: {  // swap with the next step
            if (k + 1 >= n) {
                return size;
            }
            const step_pos_t *t   = &steps[k + 1];
            uint8_t          *tmp = malloc(s->f.total);
            if (tmp == NULL) {
                return size;
            }
            memcpy(tmp, in + s->off, s->f.total);
            memmove(in + s->off, in + t->off, t->f.total);
            memcpy(in + s->off + t->f.total, tmp, s->f.total);
            free(tmp);
            return size;
        }
        default: {  // insert a new step before step k
            size_t h = new_step_header(hdr, r >> 8);
            return (size + h <= max) ? splice(in, size, s->off, 0, hdr, h) : size;
        }
    }
}

static size_t fuzz_mutate_step_head(uint8_t *in, size_t size, unsigned int r)
{
    step_pos_t steps[FUZZ_MAX_STEPS];
    size_t     n = index_steps(in, size, steps);
    if (n == 0) {
        return size;
    }
    const step_pos_t *s = &steps[(r >> 2) % n];
    if (s->f.spec == NULL || s->f.body_off < 4) {
        return size;  // raw lane or truncated header
    }

    if ((r & 1) == 0 && fuzz_cmd_count > 0) {
        /* Keep another command only if the step frames the same: a different
         * length-field width or a max_len that clamps the body would move
         * every following step. */
        const uint8_t old = in[s->off];
        fuzz_frame_t  f;
        in[s->off] = (uint8_t) ((r >> 8) % fuzz_cmd_count);
        fuzz_frame_step(in + s->off, size - s->off, &f);
        if (f.len_bytes != s->f.len_bytes || f.total != s->f.total) {
            in[s->off] = old;
        }
    }
    else {
        in[s->off + 1 + ((r >> 1) & 1)] = (uint8_t) (r >> 8);
    }
    return size;
}

static size_t fuzz_mutate_step_body(uint8_t *in, size_t size, size_t max, unsigned int r)
{
    step_pos_t steps[FUZZ_MAX_STEPS];
    size_t     n = index_steps(in, size, steps);
    if (n == 0) {
        return size;
    }
    const step_pos_t *s = &steps[(r >> 2) % n];
    if (s->f.body_off < s->f.len_off + s->f.len_bytes) {
        return size;  // truncated header: no length field to rewrite
    }

    size_t old_len = s->f.body_len;
    size_t cap     = s->f.spec ? s->f.spec->max_len : 255;
    size_t room    = max - (size - old_len);
    if (cap > room) {
        cap = room;
    }
    if (cap == 0) {
        return size;
    }

    uint8_t *body = malloc(cap);
    if (body == NULL) {
        return size;
    }
    size_t cur = (old_len < cap) ? old_len : cap;
    memcpy(body, in + s->off + s->f.body_off, cur);

    size_t            new_len;
    const fuzz_cmd_t *spec = s->f.spec;
    size_t            pfx  = spec ? spec->tlv_length_prefix : 0;
    if (spec && spec->tlv && spec->tlv->num_tags > 0 && cap > pfx && (r & 2) == 0) {
        current_tlv_fuzz_config = *spec->tlv;
        size_t tlv_len
            = tlv_custom_mutate(body + pfx, (cur > pfx) ? cur - pfx : 0, cap - pfx, r >> 3);
        if (pfx == 2) {
            body[0] = (uint8_t) (tlv_len >> 8);
            body[1] = (uint8_t) (tlv_len & 0xFF);
        }
        else if (pfx == 1) {
            body[0] = (uint8_t) tlv_len;
        }
        new_len = pfx + tlv_len;
    }
    else {
        new_len = LLVMFuzzerMutate(body, cur, cap);
    }

    size = splice(in, size, s->off + s->f.body_off, old_len, body, new_len);
    write_len(in, s, new_len);
    free(body);
    return size;
}

/** @brief An empty session: zero env and header, one empty step. */
static size_t bootstrap(uint8_t *in, size_t max)
{
    size_t  base = steps_offset();
    uint8_t hdr[5];
    size_t  h = new_step_header(hdr, 0);
    if (base + h > max) {
        return 0;
    }
    memset(in, 0, base);
    memcpy(in + base, hdr, h);
    return base + h;
}

size_t LLVMFuzzerCustomMutator(uint8_t *data, size_t size, size_t max_size, unsigned int seed);
size_t LLVMFuzzerCustomMutator(uint8_t *data, size_t size, size_t max_size, unsigned int seed)
{
    const size_t prefix = fuzz_prefix_size();
    if (prefix + steps_offset() >= max_size) {
        return LLVMFuzzerMutate(data, size, max_size);
    }
    if (size < prefix + steps_offset()) {
        memset(data + size, 0, prefix > size ? prefix - size : 0);
        size_t in_size = bootstrap(data + prefix, max_size - prefix);
        return in_size ? prefix + in_size : LLVMFuzzerMutate(data, size, max_size);
    }

    uint8_t     *in   = data + prefix;
    size_t       len  = size - prefix;
    size_t       max  = max_size - prefix;
    unsigned int dice = seed % 100;
    unsigned int r    = seed / 100;

    if (dice < MUT_PREFIX) {
        fuzz_mutate_prefix(data, prefix, r);
    }
    else if (dice < MUT_ENV) {
        len = fuzz_mutate_env(in, len, r);
    }
    else if (dice < MUT_STEPS) {
        len = fuzz_mutate_steps(in, len, max, r);
    }
    else if (dice < MUT_HEAD) {
        len = fuzz_mutate_step_head(in, len, r);
    }
    else if (dice < MUT_BODY) {
        len = fuzz_mutate_step_body(in, len, max, r);
    }
    else {
        len = LLVMFuzzerMutate(in, len, max);
    }
    return prefix + len;
}
