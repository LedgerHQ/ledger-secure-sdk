/* Absolution dispatcher for BIP32 path patterns (random patterns and paths against a naive oracle).
 */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "bip32_path_pattern.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
};
FUZZ_COMMAND_COUNT();

typedef struct {
    const uint8_t *data;
    size_t         left;
} cursor_t;

static uint8_t next_byte(cursor_t *c)
{
    if (c->left == 0) {
        return 0;
    }
    c->left--;
    return *c->data++;
}

/* Small indexes, plus the largest ones where the edge cases are. */
static uint32_t index_from(uint8_t b)
{
    return (b < 240) ? b : 0x7FFFFFFFu - (uint32_t) (255 - b);
}

static void *alloc_exact(size_t size)
{
    void *p = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(p != NULL);
    return p;
}

/* Build a pattern from the input; its levels are in an exact-size heap buffer. */
static bip32_path_pattern_t build_pattern(cursor_t *c, int id)
{
    size_t         count  = next_byte(c) % 7;
    uint8_t        e      = next_byte(c);
    bip32_level_t *levels = alloc_exact(count * sizeof(*levels));

    for (size_t i = 0; i < count; i++) {
        uint8_t kind = next_byte(c) % 3;

        levels[i].hardening = (kind == 0)   ? BIP32_HARDENED_NO
                              : (kind == 1) ? BIP32_HARDENED_YES
                                            : BIP32_HARDENED_EITHER;
        levels[i].min       = index_from(next_byte(c));
        levels[i].max       = index_from(next_byte(c));
    }

    bip32_path_pattern_t pattern = {
        .id                   = id,
        .levels               = levels,
        .levels_count         = count,
        .max_extra_unhardened = (e >= 250) ? BIP32_PATH_ANY_EXTRA : (size_t) (e % 6),
    };
    return pattern;
}

/* The rules, written as plainly as possible. */
static bool oracle(const uint32_t *path, size_t len, const bip32_path_pattern_t *p)
{
    if (len < p->levels_count) {
        return false;
    }
    if ((p->max_extra_unhardened != BIP32_PATH_ANY_EXTRA)
        && ((len - p->levels_count) > p->max_extra_unhardened)) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        bool     hardened = (path[i] >> 31) != 0;
        uint32_t index    = path[i] & 0x7FFFFFFFu;

        if (i >= p->levels_count) {
            if (hardened) {
                return false;
            }
            continue;
        }
        const bip32_level_t *level = &p->levels[i];

        if ((level->hardening == BIP32_HARDENED_YES) && !hardened) {
            return false;
        }
        if ((level->hardening == BIP32_HARDENED_NO) && hardened) {
            return false;
        }
        if ((index < level->min) || (index > level->max)) {
            return false;
        }
    }
    return true;
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 1) {
        return;
    }

    cursor_t             c = {fuzz_tail_ptr, fuzz_tail_len};
    bip32_path_pattern_t patterns[2];

    patterns[0] = build_pattern(&c, 0);
    patterns[1] = build_pattern(&c, 1);

    size_t    len  = next_byte(&c) % 9;
    uint32_t *path = alloc_exact(len * sizeof(*path));

    for (size_t i = 0; i < len; i++) {
        uint32_t index = index_from(next_byte(&c));
        uint32_t flag  = next_byte(&c) & 1;

        path[i] = index | (flag << 31);
    }

    bool first  = oracle(path, len, &patterns[0]);
    bool second = oracle(path, len, &patterns[1]);

    FUZZ_CHECK(bip32_path_matches_pattern(path, len, &patterns[0]) == first);
    FUZZ_CHECK(bip32_path_matches_pattern(path, len, &patterns[1]) == second);

    int expected = first ? 0 : (second ? 1 : BIP32_PATH_NO_MATCH);
    FUZZ_CHECK(bip32_path_match(path, len, patterns, 2) == expected);
    FUZZ_CHECK(bip32_path_match(path, len, &patterns[1], 1) == (second ? 1 : BIP32_PATH_NO_MATCH));

    free(path);
    free((void *) patterns[0].levels);
    free((void *) patterns[1].levels);
}
