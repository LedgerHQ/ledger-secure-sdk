/* Absolution dispatcher for BIP44 standard paths (random rules and paths against a plain
 * reference). */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "bip44_standard.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
};
FUZZ_COMMAND_COUNT();

#define H(index) ((index) | 0x80000000u)

static const uint32_t default_purposes[] = {44, 49, 84, 86, 87, 45, 48};
static const uint32_t known_purposes[]   = {44, 49, 84, 86, 87, 45, 48, 1852};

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

/* Indexes of the rules beyond a byte: purpose 1852 and the Electrum path. */
static const uint32_t large_indexes[] = {1852, 4541509, 1112098098, 1851};

/* Small indexes, the large ones above, and the largest ones where the edge cases are. */
static uint32_t index_from(uint8_t b)
{
    if (b < 236) {
        return b;
    }
    if (b < 240) {
        return large_indexes[b - 236];
    }
    return 0x7FFFFFFFu - (uint32_t) (255 - b);
}

static bool in_list(uint32_t value, const uint32_t *list, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (list[i] == value) {
            return true;
        }
    }
    return false;
}

/* The rules, written as plainly as possible. */
static bool reference(const uint32_t *path,
                      size_t          len,
                      const uint32_t *purposes,
                      size_t          purposes_count,
                      const uint32_t *coins,
                      size_t          coins_count,
                      uint32_t        max_account,
                      bool            electrum)
{
    if (electrum && len == 2 && path[0] == H(4541509) && path[1] == H(1112098098)) {
        return true;
    }
    if (len < 3) {
        return false;
    }
    uint32_t purpose = path[0] & 0x7FFFFFFFu;

    if (!in_list(purpose, purposes, purposes_count)) {
        return false;
    }
    size_t hardened_len = (purpose == 48) ? 4 : 3;

    if (len < hardened_len) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        bool hardened = (path[i] >> 31) != 0;

        if ((i < hardened_len) != hardened) {
            return false;
        }
    }
    if (!in_list(path[1] & 0x7FFFFFFFu, coins, coins_count)) {
        return false;
    }
    if ((path[2] & 0x7FFFFFFFu) > max_account) {
        return false;
    }
    if (purpose == 48) {
        uint32_t script_type = path[3] & 0x7FFFFFFFu;

        if (script_type != 1 && script_type != 2) {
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

    cursor_t c = {fuzz_tail_ptr, fuzz_tail_len};

    uint32_t coins[2];
    coins[0]             = index_from(next_byte(&c));
    coins[1]             = index_from(next_byte(&c));
    uint8_t  flags       = next_byte(&c);
    size_t   coins_count = (flags & 1) ? 2 : 1;
    bool     electrum    = (flags & 2) != 0;
    uint32_t max_account = index_from(next_byte(&c));
    uint8_t  mask        = next_byte(&c);

    /* A mask of zero means the default purposes. */
    uint32_t purposes[sizeof(known_purposes) / sizeof(known_purposes[0])];
    size_t   purposes_count = 0;

    for (size_t i = 0; i < sizeof(known_purposes) / sizeof(known_purposes[0]); i++) {
        if (mask & (1u << i)) {
            purposes[purposes_count++] = known_purposes[i];
        }
    }

    static const bip32_level_t electrum_levels[]
        = {BIP32_LEVEL_HARDENED(4541509), BIP32_LEVEL_HARDENED(1112098098)};
    static const bip32_path_pattern_t electrum_patterns[] = {BIP32_PATTERN(0, electrum_levels, 0)};

    bip44_standard_t rules = {
        .purposes         = (mask == 0) ? NULL : purposes,
        .purposes_count   = purposes_count,
        .coin_types       = coins,
        .coin_types_count = coins_count,
        .max_account      = max_account,
        .extra            = electrum ? electrum_patterns : NULL,
        .extra_count      = electrum ? 1 : 0,
    };

    size_t    len  = next_byte(&c) % 9;
    uint32_t *path = malloc(len > 0 ? len * sizeof(*path) : 1);
    FUZZ_CHECK(path != NULL);
    for (size_t i = 0; i < len; i++) {
        uint32_t index = index_from(next_byte(&c));
        uint32_t flag  = next_byte(&c) & 1;

        path[i] = index | (flag << 31);
    }

    bool expected
        = (mask == 0)
              ? reference(path,
                          len,
                          default_purposes,
                          sizeof(default_purposes) / sizeof(default_purposes[0]),
                          coins,
                          coins_count,
                          max_account,
                          electrum)
              : reference(
                  path, len, purposes, purposes_count, coins, coins_count, max_account, electrum);

    FUZZ_CHECK(bip44_is_standard(path, len, &rules) == expected);

    free(path);
}
