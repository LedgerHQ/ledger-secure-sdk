#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "bip44_standard.h"
#include "os_utils.h"

#define H(index) ((index) | 0x80000000u)

/* Behaviour of the standard path check of the Bitcoin application (is_path_safe_for_pubkey_export),
 * with the coin type and the largest account as parameters. Kept as the reference the module is
 * compared with. */
static bool bitcoin_reference(const uint32_t *path, size_t len, uint32_t coin, uint32_t max_account)
{
    if (len == 2 && path[0] == H(4541509) && path[1] == H(1112098098)) {
        return true;
    }
    if (len < 3) {
        return false;
    }
    uint32_t purpose = path[0] & 0x7FFFFFFF;
    size_t   hardened_len;

    switch (purpose) {
        case 44:
        case 49:
        case 84:
        case 86:
        case 87:
        case 45:
            hardened_len = 3;
            break;
        case 48:
            hardened_len = 4;
            break;
        default:
            return false;
    }
    if (len < hardened_len) {
        return false;
    }
    for (size_t i = 0; i < hardened_len; i++) {
        if (path[i] < 0x80000000) {
            return false;
        }
    }
    for (size_t i = hardened_len; i < len; i++) {
        if (path[i] >= 0x80000000) {
            return false;
        }
    }
    if ((path[1] & 0x7FFFFFFF) != coin) {
        return false;
    }
    if ((path[2] & 0x7FFFFFFF) > max_account) {
        return false;
    }
    if (purpose == 48) {
        uint32_t script_type = path[3] & 0x7FFFFFFF;
        if (script_type != 1 && script_type != 2) {
            return false;
        }
    }
    return true;
}

/* The path the Electrum wallet uses to derive an encryption key. */
static const bip32_level_t electrum_levels[]
    = {BIP32_LEVEL_HARDENED(4541509), BIP32_LEVEL_HARDENED(1112098098)};
static const bip32_path_pattern_t electrum[] = {BIP32_PATTERN(0, electrum_levels, 0)};

static bip44_standard_t bitcoin_rules(uint32_t coin_type)
{
    static uint32_t coin_storage[2];
    static size_t   next;
    uint32_t       *coin = &coin_storage[next++ % 2];

    *coin = coin_type;
    return (bip44_standard_t){
        .purposes         = NULL,
        .coin_types       = coin,
        .coin_types_count = 1,
        .max_account      = BIP44_MAX_ACCOUNT_RECOMMENDED,
        .extra            = electrum,
        .extra_count      = ARRAYLEN(electrum),
    };
}

static unsigned long compared;

static void compare(const uint32_t         *path,
                    size_t                  len,
                    const bip44_standard_t *mainnet,
                    const bip44_standard_t *testnet)
{
    compared++;
    if ((bip44_is_standard(path, len, mainnet)
         != bitcoin_reference(path, len, 0, BIP44_MAX_ACCOUNT_RECOMMENDED))
        || (bip44_is_standard(path, len, testnet)
            != bitcoin_reference(path, len, 1, BIP44_MAX_ACCOUNT_RECOMMENDED))) {
        char   message[128];
        size_t pos = 0;

        for (size_t i = 0; i < len && pos + 12 < sizeof(message); i++) {
            pos += (size_t) snprintf(
                message + pos, sizeof(message) - pos, "%x/", (unsigned) path[i]);
        }
        message[pos] = '\0';
        TEST_FAIL_MESSAGE(message);
    }
}

static void walk(const uint32_t         *values,
                 size_t                  count,
                 uint32_t               *path,
                 size_t                  depth,
                 size_t                  len,
                 const bip44_standard_t *mainnet,
                 const bip44_standard_t *testnet)
{
    if (depth == len) {
        compare(path, len, mainnet, testnet);
        return;
    }
    for (size_t i = 0; i < count; i++) {
        path[depth] = values[i];
        walk(values, count, path, depth + 1, len, mainnet, testnet);
    }
}

void test_matches_the_bitcoin_reference_on_every_short_path(void)
{
    // Interesting indexes, each both hardened and not.
    static const uint32_t base[]
        = {0, 1, 2, 3, 44, 45, 48, 49, 84, 86, 87, 100, 101, 4541509, 1112098098, 0x7FFFFFFF};
    static const uint32_t  medium[] = {0, 1, 2, 44, 48, 87, 100, 101, 4541509, 1112098098};
    static const uint32_t  few[]    = {0, 1, 44, 48, 100, 101};
    const bip44_standard_t mainnet  = bitcoin_rules(0);
    const bip44_standard_t testnet  = bitcoin_rules(1);
    uint32_t               full[2 * ARRAYLEN(base)];
    uint32_t               mid[2 * ARRAYLEN(medium)];
    uint32_t               reduced[2 * ARRAYLEN(few)];
    uint32_t               path[6];

    for (size_t i = 0; i < ARRAYLEN(base); i++) {
        full[2 * i]     = base[i];
        full[2 * i + 1] = H(base[i]);
    }
    for (size_t i = 0; i < ARRAYLEN(medium); i++) {
        mid[2 * i]     = medium[i];
        mid[2 * i + 1] = H(medium[i]);
    }
    for (size_t i = 0; i < ARRAYLEN(few); i++) {
        reduced[2 * i]     = few[i];
        reduced[2 * i + 1] = H(few[i]);
    }

    compared = 0;
    for (size_t len = 0; len <= 3; len++) {
        walk(full, ARRAYLEN(full), path, 0, len, &mainnet, &testnet);
    }
    walk(mid, ARRAYLEN(mid), path, 0, 4, &mainnet, &testnet);
    walk(reduced, ARRAYLEN(reduced), path, 0, 5, &mainnet, &testnet);
    // A longer path only matters through its unhardened steps.
    walk(reduced, 6, path, 0, 6, &mainnet, &testnet);
    TEST_ASSERT_TRUE(compared > 400000);
}

void test_known_paths(void)
{
    const bip44_standard_t rules           = bitcoin_rules(0);
    const uint32_t         bip44[]         = {H(44), H(0), H(0), 0, 5};
    const uint32_t         bip84[]         = {H(84), H(0), H(3), 1, 0};
    const uint32_t         account[]       = {H(86), H(0), H(0)};
    const uint32_t         multisig[]      = {H(48), H(0), H(0), H(2)};
    const uint32_t         bad_script[]    = {H(48), H(0), H(0), H(3)};
    const uint32_t         bip45[]         = {H(45), H(0), H(0)};
    const uint32_t         ethereum[]      = {H(44), H(60), H(0), 0, 0};
    const uint32_t         too_big[]       = {H(44), H(0), H(101)};
    const uint32_t         hardened_tail[] = {H(44), H(0), H(0), H(0)};
    const uint32_t         unhardened[]    = {44, H(0), H(0)};
    const uint32_t         unknown[]       = {H(1852), H(0), H(0)};
    const uint32_t         master[]        = {0};

    TEST_ASSERT_TRUE(bip44_is_standard(bip44, 5, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(bip84, 5, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(account, 3, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(multisig, 4, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(bip45, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(bad_script, 4, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(ethereum, 5, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(too_big, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(hardened_tail, 4, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(unhardened, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(unknown, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(master, 0, &rules));
}

void test_the_largest_account_is_included(void)
{
    uint32_t         coin[]  = {0};
    bip44_standard_t rules   = {.coin_types = coin, .coin_types_count = 1, .max_account = 5};
    const uint32_t   last[]  = {H(44), H(0), H(5)};
    const uint32_t   after[] = {H(44), H(0), H(6)};
    const uint32_t   first[] = {H(44), H(0), H(0)};

    TEST_ASSERT_TRUE(bip44_is_standard(last, 3, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(first, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(after, 3, &rules));
    rules.max_account = 0;
    TEST_ASSERT_TRUE(bip44_is_standard(first, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(last, 3, &rules));
}

void test_several_coin_types(void)
{
    const uint32_t         coins[] = {0, 1, 2301};
    const bip44_standard_t rules = {.coin_types = coins, .coin_types_count = 3, .max_account = 100};
    const uint32_t         first[]  = {H(44), H(0), H(0)};
    const uint32_t         second[] = {H(84), H(1), H(0)};
    const uint32_t         third[]  = {H(49), H(2301), H(0)};
    const uint32_t         other[]  = {H(44), H(2), H(0)};

    TEST_ASSERT_TRUE(bip44_is_standard(first, 3, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(second, 3, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(third, 3, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(other, 3, &rules));
}

void test_the_purposes_can_be_restricted(void)
{
    const uint32_t         coin[]     = {0};
    const uint32_t         purposes[] = {44, 49, 84, 86, 45, 48};
    const bip44_standard_t all = {.coin_types = coin, .coin_types_count = 1, .max_account = 100};
    const bip44_standard_t restricted = {.purposes         = purposes,
                                         .purposes_count   = ARRAYLEN(purposes),
                                         .coin_types       = coin,
                                         .coin_types_count = 1,
                                         .max_account      = 100};
    const uint32_t         bip87[]    = {H(87), H(0), H(0)};
    const uint32_t         bip84[]    = {H(84), H(0), H(0)};

    TEST_ASSERT_TRUE(bip44_is_standard(bip87, 3, &all));
    TEST_ASSERT_FALSE(bip44_is_standard(bip87, 3, &restricted));
    TEST_ASSERT_TRUE(bip44_is_standard(bip84, 3, &restricted));
}

void test_another_purpose_has_three_hardened_levels(void)
{
    const uint32_t         coin[]     = {1815};
    const uint32_t         purposes[] = {1852};
    const bip44_standard_t rules      = {.purposes         = purposes,
                                         .purposes_count   = 1,
                                         .coin_types       = coin,
                                         .coin_types_count = 1,
                                         .max_account      = 100};
    const uint32_t         payment[]  = {H(1852), H(1815), H(0), 0, 7};
    const uint32_t         other[]    = {H(44), H(1815), H(0), 0, 7};

    TEST_ASSERT_TRUE(bip44_is_standard(payment, 5, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(other, 5, &rules));
}

void test_extra_paths(void)
{
    static const bip32_level_t first[]  = {BIP32_LEVEL_HARDENED(44),
                                           BIP32_LEVEL_HARDENED(88),
                                           BIP32_LEVEL_HARDENED(4541509),
                                           BIP32_LEVEL_HARDENED(1112098098)};
    static const bip32_level_t second[] = {BIP32_LEVEL_HARDENED(0), BIP32_LEVEL_HARDENED(45342)};
    static const bip32_path_pattern_t extra[]
        = {BIP32_PATTERN(1, first, 0), BIP32_PATTERN(2, second, 0)};
    const uint32_t         coin[] = {0};
    const bip44_standard_t rules  = {.coin_types       = coin,
                                     .coin_types_count = 1,
                                     .max_account      = 100,
                                     .extra            = extra,
                                     .extra_count      = ARRAYLEN(extra)};
    const uint32_t         a[]    = {H(44), H(88), H(4541509), H(1112098098)};
    const uint32_t         b[]    = {H(0), H(45342)};
    const uint32_t         c[]    = {H(0), H(45343)};
    const uint32_t         d[]    = {H(44), H(0), H(0)};

    TEST_ASSERT_TRUE(bip44_is_standard(a, 4, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(b, 2, &rules));
    TEST_ASSERT_FALSE(bip44_is_standard(c, 2, &rules));
    // The standard paths are still accepted.
    TEST_ASSERT_TRUE(bip44_is_standard(d, 3, &rules));
}

void test_without_coin_types_only_the_extra_paths_are_standard(void)
{
    const bip44_standard_t rules
        = {.max_account = 100, .extra = electrum, .extra_count = ARRAYLEN(electrum)};
    const uint32_t bip44[] = {H(44), H(0), H(0)};
    const uint32_t key[]   = {H(4541509), H(1112098098)};

    TEST_ASSERT_FALSE(bip44_is_standard(bip44, 3, &rules));
    TEST_ASSERT_TRUE(bip44_is_standard(key, 2, &rules));
}

void test_invalid_parameters(void)
{
    const uint32_t         path[] = {H(44), H(0), H(0)};
    const uint32_t         coin[] = {0};
    const bip44_standard_t no_array
        = {.coin_types = NULL, .coin_types_count = 3, .max_account = 100};
    const bip44_standard_t no_extra   = {.coin_types       = coin,
                                         .coin_types_count = 1,
                                         .max_account      = 100,
                                         .extra            = NULL,
                                         .extra_count      = 2};
    const bip44_standard_t no_purpose = {.purposes         = NULL,
                                         .purposes_count   = 4,
                                         .coin_types       = coin,
                                         .coin_types_count = 1,
                                         .max_account      = 100};
    const uint32_t         other[]    = {H(44), H(1), H(0)};

    TEST_ASSERT_FALSE(bip44_is_standard(path, 3, NULL));
    TEST_ASSERT_FALSE(bip44_is_standard(NULL, 3, &no_extra));
    TEST_ASSERT_FALSE(bip44_is_standard(path, 3, &no_array));
    TEST_ASSERT_TRUE(bip44_is_standard(path, 3, &no_extra));
    TEST_ASSERT_FALSE(bip44_is_standard(other, 3, &no_extra));
    // NULL purposes mean the default ones, whatever the count.
    TEST_ASSERT_TRUE(bip44_is_standard(path, 3, &no_purpose));
}

void test_recommended_limits(void)
{
    TEST_ASSERT_EQUAL_UINT32(100, BIP44_MAX_ACCOUNT_RECOMMENDED);
    TEST_ASSERT_EQUAL_UINT32(50000, BIP44_MAX_ADDRESS_INDEX_RECOMMENDED);
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_known_paths);
    RUN_TEST(test_the_largest_account_is_included);
    RUN_TEST(test_several_coin_types);
    RUN_TEST(test_the_purposes_can_be_restricted);
    RUN_TEST(test_another_purpose_has_three_hardened_levels);
    RUN_TEST(test_extra_paths);
    RUN_TEST(test_without_coin_types_only_the_extra_paths_are_standard);
    RUN_TEST(test_invalid_parameters);
    RUN_TEST(test_recommended_limits);
    RUN_TEST(test_matches_the_bitcoin_reference_on_every_short_path);
    return UNITY_END();
}
