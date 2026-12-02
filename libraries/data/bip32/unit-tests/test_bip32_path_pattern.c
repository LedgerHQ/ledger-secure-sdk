#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#include "bip32_path_pattern.h"
#include "os_utils.h"

#define H(index) ((index) | 0x80000000u)

// ---------------------------------------------------------------------------------------------
// Rules of a single level
// ---------------------------------------------------------------------------------------------

static bool matches(const bip32_level_t *levels,
                    size_t               count,
                    size_t               extra,
                    const uint32_t      *path,
                    size_t               len)
{
    bip32_path_pattern_t pattern = {0, levels, count, extra};

    return bip32_path_matches_pattern(path, len, &pattern);
}

void test_matches_levels(void)
{
    const bip32_level_t levels[]   = {BIP32_LEVEL_HARDENED(44), BIP32_LEVEL_HARDENED_UP_TO(5)};
    const uint32_t      path[]     = {H(44), H(3), 0, 7};
    const uint32_t      bad_path[] = {H(44), H(6)};

    TEST_ASSERT_TRUE(bip32_path_matches_levels(path, 4, levels, 2, BIP32_PATH_ANY_EXTRA));
    TEST_ASSERT_FALSE(bip32_path_matches_levels(path, 4, levels, 2, 1));
    TEST_ASSERT_FALSE(bip32_path_matches_levels(bad_path, 2, levels, 2, 0));
    TEST_ASSERT_FALSE(bip32_path_matches_levels(path, 4, NULL, 2, 0));
    TEST_ASSERT_TRUE(bip32_path_matches_levels(NULL, 0, NULL, 0, 0));
}

void test_hardening_rules(void)
{
    const bip32_level_t hardened[]   = {BIP32_LEVEL_HARDENED(44)};
    const bip32_level_t unhardened[] = {BIP32_LEVEL_UNHARDENED(44)};
    const bip32_level_t either[]     = {BIP32_LEVEL_ANY_UP_TO(44)};
    const uint32_t      h44[]        = {H(44)};
    const uint32_t      u44[]        = {44};

    TEST_ASSERT_TRUE(matches(hardened, 1, 0, h44, 1));
    TEST_ASSERT_FALSE(matches(hardened, 1, 0, u44, 1));
    TEST_ASSERT_FALSE(matches(unhardened, 1, 0, h44, 1));
    TEST_ASSERT_TRUE(matches(unhardened, 1, 0, u44, 1));
    TEST_ASSERT_TRUE(matches(either, 1, 0, h44, 1));
    TEST_ASSERT_TRUE(matches(either, 1, 0, u44, 1));
}

void test_exact_index(void)
{
    const bip32_level_t level[] = {BIP32_LEVEL_HARDENED(44)};
    const uint32_t      below[] = {H(43)};
    const uint32_t      above[] = {H(45)};

    TEST_ASSERT_FALSE(matches(level, 1, 0, below, 1));
    TEST_ASSERT_FALSE(matches(level, 1, 0, above, 1));
}

void test_ranges_include_their_bounds(void)
{
    const bip32_level_t up_to[] = {BIP32_LEVEL_UNHARDENED_UP_TO(5)};
    const bip32_level_t range[] = {BIP32_LEVEL_HARDENED_RANGE(2, 4)};
    uint32_t            path[1];

    for (uint32_t v = 0; v <= 7; v++) {
        path[0] = v;
        TEST_ASSERT_EQUAL(v <= 5, matches(up_to, 1, 0, path, 1));
        path[0] = H(v);
        TEST_ASSERT_EQUAL(v >= 2 && v <= 4, matches(range, 1, 0, path, 1));
    }
}

void test_range_ignores_the_hardened_bit(void)
{
    const bip32_level_t hardened_any[]       = {BIP32_LEVEL_HARDENED_UP_TO(0x7FFFFFFF)};
    const bip32_level_t unhardened_any[]     = {BIP32_LEVEL_UNHARDENED_UP_TO(0x7FFFFFFF)};
    const bip32_level_t whole[]              = {BIP32_LEVEL_ANY};
    const uint32_t      largest_hardened[]   = {0xFFFFFFFFu};
    const uint32_t      largest_unhardened[] = {0x7FFFFFFFu};

    TEST_ASSERT_TRUE(matches(hardened_any, 1, 0, largest_hardened, 1));
    TEST_ASSERT_FALSE(matches(hardened_any, 1, 0, largest_unhardened, 1));
    TEST_ASSERT_TRUE(matches(unhardened_any, 1, 0, largest_unhardened, 1));
    TEST_ASSERT_FALSE(matches(unhardened_any, 1, 0, largest_hardened, 1));
    TEST_ASSERT_TRUE(matches(whole, 1, 0, largest_hardened, 1));
    TEST_ASSERT_TRUE(matches(whole, 1, 0, largest_unhardened, 1));
}

// ---------------------------------------------------------------------------------------------
// Length and extra steps
// ---------------------------------------------------------------------------------------------

void test_length_must_cover_the_levels(void)
{
    const bip32_level_t levels[] = {BIP32_LEVEL_HARDENED(44), BIP32_LEVEL_HARDENED(0)};
    const uint32_t      path[]   = {H(44), H(0), 0, 1};

    TEST_ASSERT_FALSE(matches(levels, 2, 0, path, 0));
    TEST_ASSERT_FALSE(matches(levels, 2, 0, path, 1));
    TEST_ASSERT_TRUE(matches(levels, 2, 0, path, 2));
    TEST_ASSERT_FALSE(matches(levels, 2, 0, path, 3));
    TEST_ASSERT_FALSE(matches(levels, 2, 0, path, 4));
}

void test_extra_steps_are_counted_and_unhardened(void)
{
    const bip32_level_t levels[]   = {BIP32_LEVEL_HARDENED(44)};
    const uint32_t      path[]     = {H(44), 0, 1, 2};
    const uint32_t      hardened[] = {H(44), 0, H(1)};

    TEST_ASSERT_TRUE(matches(levels, 1, 3, path, 4));
    TEST_ASSERT_TRUE(matches(levels, 1, 2, path, 3));
    TEST_ASSERT_FALSE(matches(levels, 1, 2, path, 4));
    TEST_ASSERT_FALSE(matches(levels, 1, 0, path, 2));
    // An extra step is never hardened.
    TEST_ASSERT_FALSE(matches(levels, 1, 2, hardened, 3));
    TEST_ASSERT_TRUE(matches(levels, 1, 2, hardened, 2));
}

void test_any_number_of_extra_steps(void)
{
    const bip32_level_t levels[] = {BIP32_LEVEL_HARDENED(44)};
    uint32_t            path[64] = {H(44)};

    TEST_ASSERT_TRUE(matches(levels, 1, BIP32_PATH_ANY_EXTRA, path, 1));
    TEST_ASSERT_TRUE(matches(levels, 1, BIP32_PATH_ANY_EXTRA, path, 64));
}

void test_empty_path(void)
{
    const bip32_level_t  one[]            = {BIP32_LEVEL_HARDENED(44)};
    bip32_path_pattern_t master           = {0, NULL, 0, 0};
    bip32_path_pattern_t master_and_steps = {0, NULL, 0, 2};
    const uint32_t       steps[]          = {0, 1};

    TEST_ASSERT_TRUE(bip32_path_matches_pattern(NULL, 0, &master));
    TEST_ASSERT_FALSE(bip32_path_matches_pattern(steps, 1, &master));
    TEST_ASSERT_TRUE(bip32_path_matches_pattern(steps, 2, &master_and_steps));
    TEST_ASSERT_FALSE(matches(one, 1, 0, NULL, 0));
}

// ---------------------------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------------------------

enum {
    WALLET  = 7,
    SPECIAL = 9
};

void test_first_matching_pattern_wins(void)
{
    const bip32_level_t        narrow[] = {BIP32_LEVEL_HARDENED(44), BIP32_LEVEL_HARDENED(0)};
    const bip32_level_t        wide[]   = {BIP32_LEVEL_HARDENED(44), BIP32_LEVEL_ANY};
    const bip32_path_pattern_t table[]  = {
        BIP32_PATTERN(SPECIAL, narrow, 0),
        BIP32_PATTERN(WALLET, wide, 0),
    };
    const uint32_t zero[]  = {H(44), H(0)};
    const uint32_t one[]   = {H(44), H(1)};
    const uint32_t other[] = {H(45), H(0)};

    TEST_ASSERT_EQUAL_INT(SPECIAL, bip32_path_match(zero, 2, table, ARRAYLEN(table)));
    TEST_ASSERT_EQUAL_INT(WALLET, bip32_path_match(one, 2, table, ARRAYLEN(table)));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(other, 2, table, ARRAYLEN(table)));
}

void test_table_edge_cases(void)
{
    const bip32_level_t        level[] = {BIP32_LEVEL_HARDENED(44)};
    const bip32_path_pattern_t table[] = {BIP32_PATTERN(0, level, 0)};
    const uint32_t             path[]  = {H(44)};

    // The id of a pattern may be 0.
    TEST_ASSERT_EQUAL_INT(0, bip32_path_match(path, 1, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(path, 1, table, 0));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(path, 1, NULL, 0));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(path, 1, NULL, 3));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(NULL, 1, table, 1));
    TEST_ASSERT_FALSE(bip32_path_matches_pattern(path, 1, NULL));
}

void test_pattern_with_missing_levels_never_matches(void)
{
    bip32_path_pattern_t broken = {1, NULL, 2, 0};
    const uint32_t       path[] = {H(44), H(0)};

    TEST_ASSERT_FALSE(bip32_path_matches_pattern(path, 2, &broken));
}

// ---------------------------------------------------------------------------------------------
// Cardano: classification of the paths of its key families
// ---------------------------------------------------------------------------------------------

typedef enum {
    CARDANO_ORDINARY_ACCOUNT,
    CARDANO_MULTISIG_ACCOUNT,
    CARDANO_ORDINARY_PAYMENT_KEY,
    CARDANO_MULTISIG_PAYMENT_KEY,
    CARDANO_ORDINARY_STAKING_KEY,
    CARDANO_MULTISIG_STAKING_KEY,
    CARDANO_ORDINARY_DREP_KEY,
    CARDANO_MULTISIG_DREP_KEY,
    CARDANO_COMMITTEE_COLD_KEY,
    CARDANO_COMMITTEE_HOT_KEY,
    CARDANO_MINT_KEY,
    CARDANO_POOL_COLD_KEY,
    CARDANO_VOTE_ACCOUNT,
    CARDANO_VOTE_KEY,
    CARDANO_INVALID,
} cardano_class_t;

#define ACCOUNT            BIP32_LEVEL_HARDENED_UP_TO(0x7FFFFFFF)
#define ADDRESS            BIP32_LEVEL_ANY
#define UADDRESS           BIP32_LEVEL_UNHARDENED_UP_TO(0x7FFFFFFF)
#define ROLE(r)            BIP32_LEVEL_UNHARDENED(r)
#define WALLET_OF(purpose) BIP32_LEVEL_HARDENED(purpose), BIP32_LEVEL_HARDENED(1815)

static const bip32_level_t byron_account[] = {WALLET_OF(44), ACCOUNT};
static const bip32_level_t byron_payment[]
    = {WALLET_OF(44), ACCOUNT, BIP32_LEVEL_UNHARDENED_UP_TO(1), ADDRESS};
static const bip32_level_t shelley_account[] = {WALLET_OF(1852), ACCOUNT};
static const bip32_level_t shelley_payment[]
    = {WALLET_OF(1852), ACCOUNT, BIP32_LEVEL_UNHARDENED_UP_TO(1), ADDRESS};
static const bip32_level_t shelley_staking[]  = {WALLET_OF(1852), ACCOUNT, ROLE(2), UADDRESS};
static const bip32_level_t shelley_drep[]     = {WALLET_OF(1852), ACCOUNT, ROLE(3), UADDRESS};
static const bip32_level_t committee_cold[]   = {WALLET_OF(1852), ACCOUNT, ROLE(4), UADDRESS};
static const bip32_level_t committee_hot[]    = {WALLET_OF(1852), ACCOUNT, ROLE(5), UADDRESS};
static const bip32_level_t multisig_account[] = {WALLET_OF(1854), ACCOUNT};
static const bip32_level_t multisig_payment[] = {WALLET_OF(1854), ACCOUNT, ROLE(0), UADDRESS};
static const bip32_level_t multisig_staking[] = {WALLET_OF(1854), ACCOUNT, ROLE(2), UADDRESS};
static const bip32_level_t multisig_drep[]    = {WALLET_OF(1854), ACCOUNT, ROLE(3), UADDRESS};
static const bip32_level_t mint[]             = {WALLET_OF(1855), ACCOUNT};
static const bip32_level_t pool_cold[]        = {WALLET_OF(1853), BIP32_LEVEL_HARDENED(0), ACCOUNT};
static const bip32_level_t vote_account[]     = {WALLET_OF(1694), ACCOUNT};
static const bip32_level_t vote_key[]         = {WALLET_OF(1694), ACCOUNT, ROLE(0), UADDRESS};

static const bip32_path_pattern_t cardano[] = {
    BIP32_PATTERN(CARDANO_ORDINARY_ACCOUNT, byron_account, 0),
    BIP32_PATTERN(CARDANO_ORDINARY_ACCOUNT, shelley_account, 0),
    BIP32_PATTERN(CARDANO_ORDINARY_PAYMENT_KEY, byron_payment, 0),
    BIP32_PATTERN(CARDANO_ORDINARY_PAYMENT_KEY, shelley_payment, 0),
    BIP32_PATTERN(CARDANO_ORDINARY_STAKING_KEY, shelley_staking, 0),
    BIP32_PATTERN(CARDANO_ORDINARY_DREP_KEY, shelley_drep, 0),
    BIP32_PATTERN(CARDANO_COMMITTEE_COLD_KEY, committee_cold, 0),
    BIP32_PATTERN(CARDANO_COMMITTEE_HOT_KEY, committee_hot, 0),
    BIP32_PATTERN(CARDANO_MULTISIG_ACCOUNT, multisig_account, 0),
    BIP32_PATTERN(CARDANO_MULTISIG_PAYMENT_KEY, multisig_payment, 0),
    BIP32_PATTERN(CARDANO_MULTISIG_STAKING_KEY, multisig_staking, 0),
    BIP32_PATTERN(CARDANO_MULTISIG_DREP_KEY, multisig_drep, 0),
    BIP32_PATTERN(CARDANO_MINT_KEY, mint, 0),
    BIP32_PATTERN(CARDANO_POOL_COLD_KEY, pool_cold, 0),
    BIP32_PATTERN(CARDANO_VOTE_ACCOUNT, vote_account, 0),
    BIP32_PATTERN(CARDANO_VOTE_KEY, vote_key, 0),
};

// The expected classes were produced by the path classification of the Cardano application.
typedef struct {
    const char     *description;
    uint32_t        path[5];
    size_t          len;
    cardano_class_t expected;
} cardano_vector_t;

// clang-format off
static const cardano_vector_t cardano_vectors[] = {
    {"byron account", {0x8000002c, 0x80000717, 0x80000000}, 3, CARDANO_ORDINARY_ACCOUNT},
    {"shelley account", {0x8000073c, 0x80000717, 0x80000005}, 3, CARDANO_ORDINARY_ACCOUNT},
    {"shelley external", {0x8000073c, 0x80000717, 0x80000000, 0x00000000, 0x00000000}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
    {"shelley internal", {0x8000073c, 0x80000717, 0x80000000, 0x00000001, 0x00000005}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
    {"byron external hardened address", {0x8000002c, 0x80000717, 0x80000000, 0x00000000, 0x80000007}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
    {"max reasonable", {0x8000073c, 0x80000717, 0x80000064, 0x00000001, 0x000f4240}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
    {"shelley payment max index", {0x8000073c, 0x80000717, 0x80000000, 0x00000000, 0x7fffffff}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
    {"staking", {0x8000073c, 0x80000717, 0x80000000, 0x00000002, 0x00000000}, 5, CARDANO_ORDINARY_STAKING_KEY},
    {"drep", {0x8000073c, 0x80000717, 0x80000000, 0x00000003, 0x00000000}, 5, CARDANO_ORDINARY_DREP_KEY},
    {"committee cold", {0x8000073c, 0x80000717, 0x80000000, 0x00000004, 0x00000000}, 5, CARDANO_COMMITTEE_COLD_KEY},
    {"committee hot", {0x8000073c, 0x80000717, 0x80000000, 0x00000005, 0x00000000}, 5, CARDANO_COMMITTEE_HOT_KEY},
    {"multisig account", {0x8000073e, 0x80000717, 0x80000000}, 3, CARDANO_MULTISIG_ACCOUNT},
    {"multisig payment", {0x8000073e, 0x80000717, 0x80000000, 0x00000000, 0x00000000}, 5, CARDANO_MULTISIG_PAYMENT_KEY},
    {"multisig staking", {0x8000073e, 0x80000717, 0x80000000, 0x00000002, 0x00000000}, 5, CARDANO_MULTISIG_STAKING_KEY},
    {"multisig drep", {0x8000073e, 0x80000717, 0x80000000, 0x00000003, 0x00000000}, 5, CARDANO_MULTISIG_DREP_KEY},
    {"mint", {0x8000073f, 0x80000717, 0x80000003}, 3, CARDANO_MINT_KEY},
    {"pool cold key", {0x8000073d, 0x80000717, 0x80000000, 0x80000007}, 4, CARDANO_POOL_COLD_KEY},
    {"vote account", {0x8000069e, 0x80000717, 0x80000000}, 3, CARDANO_VOTE_ACCOUNT},
    {"vote key", {0x8000069e, 0x80000717, 0x80000000, 0x00000000, 0x00000000}, 5, CARDANO_VOTE_KEY},
    {"empty", {0}, 0, CARDANO_INVALID},
    {"one level", {0x8000002c}, 1, CARDANO_INVALID},
    {"two levels", {0x8000002c, 0x80000717}, 2, CARDANO_INVALID},
    {"unhardened account", {0x8000002c, 0x80000717, 0x00000000}, 3, CARDANO_INVALID},
    {"byron staking", {0x8000002c, 0x80000717, 0x80000000, 0x00000002, 0x00000000}, 5, CARDANO_INVALID},
    {"byron drep", {0x8000002c, 0x80000717, 0x80000000, 0x00000003, 0x00000000}, 5, CARDANO_INVALID},
    {"unknown role", {0x8000073c, 0x80000717, 0x80000000, 0x00000006, 0x00000000}, 5, CARDANO_INVALID},
    {"four levels", {0x8000073c, 0x80000717, 0x80000000, 0x00000000}, 4, CARDANO_INVALID},
    {"hardened role", {0x8000073c, 0x80000717, 0x80000000, 0x80000000, 0x00000000}, 5, CARDANO_INVALID},
    {"hardened staking address", {0x8000073c, 0x80000717, 0x80000000, 0x00000002, 0x80000000}, 5, CARDANO_INVALID},
    {"multisig internal", {0x8000073e, 0x80000717, 0x80000000, 0x00000001, 0x00000000}, 5, CARDANO_INVALID},
    {"multisig hardened address", {0x8000073e, 0x80000717, 0x80000000, 0x00000000, 0x80000000}, 5, CARDANO_INVALID},
    {"unhardened mint policy", {0x8000073f, 0x80000717, 0x00000003}, 3, CARDANO_INVALID},
    {"mint with a fourth level", {0x8000073f, 0x80000717, 0x80000003, 0x00000000}, 4, CARDANO_INVALID},
    {"pool cold key, other usecase", {0x8000073d, 0x80000717, 0x80000001, 0x80000007}, 4, CARDANO_INVALID},
    {"pool cold key, unhardened index", {0x8000073d, 0x80000717, 0x80000000, 0x00000007}, 4, CARDANO_INVALID},
    {"vote key, role 1", {0x8000069e, 0x80000717, 0x80000000, 0x00000001, 0x00000000}, 5, CARDANO_INVALID},
    {"vote key, hardened address", {0x8000069e, 0x80000717, 0x80000000, 0x00000000, 0x80000000}, 5, CARDANO_INVALID},
    {"other coin type", {0x8000073c, 0x80000718, 0x80000000}, 3, CARDANO_INVALID},
    {"unhardened coin type", {0x8000073c, 0x00000717, 0x80000000}, 3, CARDANO_INVALID},
    {"unhardened purpose", {0x0000073c, 0x80000717, 0x80000000}, 3, CARDANO_INVALID},
    {"unknown purpose", {0x8000073b, 0x80000717, 0x80000000}, 3, CARDANO_INVALID},
    {"largest hardened account", {0x8000073c, 0x80000717, 0xffffffff}, 3, CARDANO_ORDINARY_ACCOUNT},
    {"shelley payment, role 1, hardened address", {0x8000073c, 0x80000717, 0x80000000, 0x00000001, 0xffffffff}, 5, CARDANO_ORDINARY_PAYMENT_KEY},
};
// clang-format on

void test_cardano_classification(void)
{
    for (size_t i = 0; i < ARRAYLEN(cardano_vectors); i++) {
        const cardano_vector_t *v  = &cardano_vectors[i];
        int                     id = bip32_path_match(v->path, v->len, cardano, ARRAYLEN(cardano));
        cardano_class_t got = (id == BIP32_PATH_NO_MATCH) ? CARDANO_INVALID : (cardano_class_t) id;

        TEST_ASSERT_EQUAL_INT_MESSAGE(v->expected, got, v->description);
    }
}

// ---------------------------------------------------------------------------------------------
// A single standard path with a bounded change and index
// ---------------------------------------------------------------------------------------------

void test_single_wallet_path(void)
{
    static const bip32_level_t levels[] = {
        BIP32_LEVEL_HARDENED(44),
        BIP32_LEVEL_HARDENED(2305),
        BIP32_LEVEL_HARDENED_UP_TO(0x7FFFFFFF),
        BIP32_LEVEL_UNHARDENED_UP_TO(1),
        BIP32_LEVEL_UNHARDENED_UP_TO(0x7FFFFFFF),
    };
    static const bip32_path_pattern_t table[]              = {BIP32_PATTERN(WALLET, levels, 0)};
    const uint32_t                    ok[]                 = {H(44), H(2305), H(3), 1, 17};
    const uint32_t                    odd_change[]         = {H(44), H(2305), H(3), 2, 17};
    const uint32_t                    hardened_index[]     = {H(44), H(2305), H(3), 0, H(17)};
    const uint32_t                    other_coin[]         = {H(44), H(2306), H(3), 0, 0};
    const uint32_t                    unhardened_account[] = {H(44), H(2305), 3, 0, 0};
    const uint32_t                    too_short[]          = {H(44), H(2305), H(3), 0};

    TEST_ASSERT_EQUAL_INT(WALLET, bip32_path_match(ok, 5, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(odd_change, 5, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(hardened_index, 5, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(other_coin, 5, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(unhardened_account, 5, table, 1));
    TEST_ASSERT_EQUAL_INT(BIP32_PATH_NO_MATCH, bip32_path_match(too_short, 4, table, 1));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_matches_levels);
    RUN_TEST(test_hardening_rules);
    RUN_TEST(test_exact_index);
    RUN_TEST(test_ranges_include_their_bounds);
    RUN_TEST(test_range_ignores_the_hardened_bit);
    RUN_TEST(test_length_must_cover_the_levels);
    RUN_TEST(test_extra_steps_are_counted_and_unhardened);
    RUN_TEST(test_any_number_of_extra_steps);
    RUN_TEST(test_empty_path);
    RUN_TEST(test_first_matching_pattern_wins);
    RUN_TEST(test_table_edge_cases);
    RUN_TEST(test_pattern_with_missing_levels_never_matches);
    RUN_TEST(test_cardano_classification);
    RUN_TEST(test_single_wallet_path);
    return UNITY_END();
}
