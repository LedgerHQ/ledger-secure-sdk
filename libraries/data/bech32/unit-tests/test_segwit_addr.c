#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "segwit_addr.h"
#include "os_utils.h"

// Vectors are the BIP 173 / BIP 350 test vectors, cross-checked with an independent decoder.

static size_t hex_to_bytes(const char *hex, uint8_t *out)
{
    size_t len = strlen(hex) / 2;

    for (size_t i = 0; i < len; i++) {
        unsigned int byte;
        sscanf(hex + 2 * i, "%2x", &byte);
        out[i] = (uint8_t) byte;
    }
    return len;
}

static void lowercase(const char *in, char *out)
{
    size_t i = 0;

    for (; in[i] != '\0'; i++) {
        out[i] = (char) tolower((unsigned char) in[i]);
    }
    out[i] = '\0';
}

static void assert_bech32_decode(const char     *input,
                                 bech32_encoding exp_enc,
                                 const char     *exp_hrp,
                                 size_t          exp_len)
{
    char    hrp[84];
    uint8_t data[84];
    size_t  data_len = 0;
    char    exp_hrp_lower[84];

    lowercase(exp_hrp, exp_hrp_lower);
    TEST_ASSERT_EQUAL_INT(exp_enc, bech32_decode(hrp, data, &data_len, input));
    TEST_ASSERT_EQUAL_STRING(exp_hrp_lower, hrp);
    TEST_ASSERT_EQUAL_UINT(exp_len, data_len);
}

void test_bech32_decode_valid(void)
{
    assert_bech32_decode("A12UEL5L", BECH32_ENCODING_BECH32, "a", 0);
    assert_bech32_decode("a12uel5l", BECH32_ENCODING_BECH32, "a", 0);
    assert_bech32_decode(
        "abcdef1qpzry9x8gf2tvdw0s3jn54khce6mua7lmqqqxw", BECH32_ENCODING_BECH32, "abcdef", 32);
    assert_bech32_decode("split1checkupstagehandshakeupstreamerranterredcaperred2y9e3w",
                         BECH32_ENCODING_BECH32,
                         "split",
                         48);
}

void test_bech32m_decode_valid(void)
{
    assert_bech32_decode("A1LQFN3A", BECH32_ENCODING_BECH32M, "a", 0);
    assert_bech32_decode(
        "abcdef1l7aum6echk45nj3s0wdvt2fg8x9yrzpqzd3ryx", BECH32_ENCODING_BECH32M, "abcdef", 32);
    assert_bech32_decode("split1checkupstagehandshakeupstreamerranterredcaperredlc445v",
                         BECH32_ENCODING_BECH32M,
                         "split",
                         48);
}

void test_bech32_decode_data_values(void)
{
    char    hrp[16];
    uint8_t data[64];
    size_t  data_len = 0;

    TEST_ASSERT_EQUAL_INT(
        BECH32_ENCODING_BECH32,
        bech32_decode(hrp, data, &data_len, "abcdef1qpzry9x8gf2tvdw0s3jn54khce6mua7lmqqqxw"));
    TEST_ASSERT_EQUAL_UINT(32, data_len);
    for (uint8_t i = 0; i < 32; i++) {
        TEST_ASSERT_EQUAL_UINT8(i, data[i]);
    }
}

void test_bech32_decode_invalid(void)
{
    const char *invalid[] = {
        "\x20"
        "1nwldj5",  // HRP character out of range
        "\x7f"
        "1axkwrx",  // HRP character out of range
        "\x80"
        "1eym55h",  // HRP character out of range
        // 91 characters
        "an84characterslonghumanreadablepartthatcontainsthenumber1andtheexcludedcharactersbio1569pv"
        "x",
        "pzry9x0s0muk",   // no separator
        "1pzry9x0s0muk",  // empty HRP
        "x1b4n0q5v",      // invalid data character
        "li1dgmt3",       // checksum too short
        "de1lg7wt\xff",   // invalid checksum character
        "A1G7SGD8",       // checksum computed with the uppercase HRP
        "10a06t8",        // too short
        "1qzzfhee",       // empty HRP
        "a12UEL5L",       // mixed case
        "a12uel5m",       // wrong checksum
    };
    char    hrp[100];
    uint8_t data[100];
    size_t  data_len;

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            BECH32_ENCODING_NONE, bech32_decode(hrp, data, &data_len, invalid[i]), invalid[i]);
    }
}

void test_bech32m_decode_invalid(void)
{
    // BIP350 invalid Bech32m strings
    const char *invalid[] = {
        "\x20"
        "1xj0phk",  // HRP character out of range
        "\x7f"
        "1g6xzxy",  // HRP character out of range
        "\x80"
        "1vctc34",  // HRP character out of range
        // 91 characters
        "an84characterslonghumanreadablepartthatcontainsthetheexcludedcharactersbioandnumber11d6pts"
        "4",
        "qyrz8wqd2c9m",   // no separator
        "1qyrz8wqd2c9m",  // empty HRP
        "y1b0jsk6g",      // invalid data character
        "lt1igcx5c0",     // invalid data character
        "in1muywd",       // checksum too short
        "mm1crxm3i",      // invalid checksum character
        "au1s5cgom",      // invalid checksum character
        "M1VUXWEZ",       // checksum computed with the uppercase HRP
        "16plkw9",        // empty HRP
        "1p2gdwpf",       // empty HRP
    };
    char    hrp[100];
    uint8_t data[100];
    size_t  data_len;

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            BECH32_ENCODING_NONE, bech32_decode(hrp, data, &data_len, invalid[i]), invalid[i]);
    }
}

void test_bech32_encode_valid(void)
{
    uint8_t all_values[32];
    char    out[128];

    for (uint8_t i = 0; i < 32; i++) {
        all_values[i] = i;
    }

    TEST_ASSERT_EQUAL_INT(1, bech32_encode(out, "a", NULL, 0, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_STRING("a12uel5l", out);
    TEST_ASSERT_EQUAL_INT(1, bech32_encode(out, "a", NULL, 0, BECH32_ENCODING_BECH32M));
    TEST_ASSERT_EQUAL_STRING("a1lqfn3a", out);

    TEST_ASSERT_EQUAL_INT(
        1, bech32_encode(out, "abcdef", all_values, sizeof(all_values), BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_STRING("abcdef1qpzry9x8gf2tvdw0s3jn54khce6mua7lmqqqxw", out);
    // The Bech32m vector carries the values from 31 down to 0.
    for (uint8_t i = 0; i < 32; i++) {
        all_values[i] = 31 - i;
    }
    TEST_ASSERT_EQUAL_INT(
        1, bech32_encode(out, "abcdef", all_values, sizeof(all_values), BECH32_ENCODING_BECH32M));
    TEST_ASSERT_EQUAL_STRING("abcdef1l7aum6echk45nj3s0wdvt2fg8x9yrzpqzd3ryx", out);
}

void test_bech32_encode_length_limit(void)
{
    uint8_t data[100] = {0};
    char    out[128];

    // 90 characters in total is the maximum.
    TEST_ASSERT_EQUAL_INT(1, bech32_encode(out, "a", data, 82, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_UINT(90, strlen(out));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", data, 83, BECH32_ENCODING_BECH32));
}

void test_bech32_encode_invalid(void)
{
    const uint8_t bad_value[]  = {0x20};
    const uint8_t good_value[] = {0x01};
    char          out[64];

    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", good_value, 1, BECH32_ENCODING_NONE));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", good_value, 1, (bech32_encoding) 7));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "", good_value, 1, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "A", good_value, 1, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a b", good_value, 1, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a\x7f", good_value, 1, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", bad_value, 1, BECH32_ENCODING_BECH32));
}

void test_bech32_encode_huge_length(void)
{
    const uint8_t data[] = {0x01};
    char          out[64];

    // 1 + 7 + (SIZE_MAX - 7) wraps to 1 with an unchecked sum.
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", data, SIZE_MAX - 7, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "a", data, SIZE_MAX, BECH32_ENCODING_BECH32));
}

void test_bech32_encode_failure_clears_output(void)
{
    const uint8_t bad_value[] = {0x01, 0x20};
    char          out[64];

    memset(out, 'X', sizeof(out));
    TEST_ASSERT_EQUAL_INT(0, bech32_encode(out, "abc", bad_value, 2, BECH32_ENCODING_BECH32));
    TEST_ASSERT_EQUAL_STRING("", out);
}

void test_bech32_decode_failure_clears_outputs(void)
{
    char    hrp[84];
    uint8_t data[84];
    size_t  data_len = 99;

    // Valid characters and case, bad checksum.
    memset(hrp, 'X', sizeof(hrp));
    TEST_ASSERT_EQUAL_INT(BECH32_ENCODING_NONE, bech32_decode(hrp, data, &data_len, "a12uel5m"));
    TEST_ASSERT_EQUAL_STRING("", hrp);
    TEST_ASSERT_EQUAL_UINT(0, data_len);
}

void test_bech32_round_trip(void)
{
    uint8_t data[40];
    char    out[128];
    char    hrp[64];
    uint8_t decoded[64];
    size_t  decoded_len;

    for (size_t i = 0; i < sizeof(data); i++) {
        data[i] = (uint8_t) ((i * 7 + 3) & 0x1f);
    }
    for (size_t len = 0; len <= sizeof(data); len++) {
        bech32_encoding enc = (len & 1) ? BECH32_ENCODING_BECH32M : BECH32_ENCODING_BECH32;

        TEST_ASSERT_EQUAL_INT(1, bech32_encode(out, "test", data, len, enc));
        TEST_ASSERT_EQUAL_INT(enc, bech32_decode(hrp, decoded, &decoded_len, out));
        TEST_ASSERT_EQUAL_STRING("test", hrp);
        TEST_ASSERT_EQUAL_UINT(len, decoded_len);
        if (len > 0) {
            TEST_ASSERT_EQUAL_UINT8_ARRAY(data, decoded, len);
        }
    }
}

typedef struct {
    const char *hrp;
    const char *address;
    int         version;
    const char *program_hex;
} segwit_vector_t;

static const segwit_vector_t segwit_valid[] = {
    {"bc",
     "BC1QW508D6QEJXTDG4Y5R3ZARVARY0C5XW7KV8F3T4",                     0,
     "751e76e8199196d454941c45d1b3a323f1433bd6"                                                              },
    {"tb",
     "tb1qrp33g0q5c5txsp9arysrx4k6zdkfs4nce4xj0gdcccefvpysxf3q0sl5k7", 0,
     "1863143c14c5166804bd19203356da136c985678cd4d27a1b8c6329604903262"                                      },
    {"bc",
     "bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqzk5jj0", 1,
     "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798"                                      },
    {"bc", "bc1sw50qgdz25j",                                           16, "751e"                            },
    {"bc", "bc1zw508d6qejxtdg4y5r3zarvaryvaxxpcs",                     2,  "751e76e8199196d454941c45d1b3a323"},
};

void test_segwit_decode_valid(void)
{
    for (size_t i = 0; i < ARRAYLEN(segwit_valid); i++) {
        const segwit_vector_t *v = &segwit_valid[i];
        uint8_t                expected[40];
        uint8_t                prog[40];
        size_t                 prog_len = 0;
        int                    ver      = -1;
        size_t                 exp_len  = hex_to_bytes(v->program_hex, expected);

        TEST_ASSERT_EQUAL_INT_MESSAGE(
            1, segwit_addr_decode(&ver, prog, &prog_len, v->hrp, v->address), v->address);
        TEST_ASSERT_EQUAL_INT(v->version, ver);
        TEST_ASSERT_EQUAL_UINT(exp_len, prog_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, prog, exp_len);
    }
}

void test_segwit_encode_valid(void)
{
    for (size_t i = 0; i < ARRAYLEN(segwit_valid); i++) {
        const segwit_vector_t *v = &segwit_valid[i];
        uint8_t                prog[40];
        char                   expected[100];
        char                   out[100];
        size_t                 prog_len = hex_to_bytes(v->program_hex, prog);

        lowercase(v->address, expected);
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            1, segwit_addr_encode(out, v->hrp, v->version, prog, prog_len), v->address);
        TEST_ASSERT_EQUAL_STRING(expected, out);
    }
}

void test_segwit_decode_invalid(void)
{
    static const struct {
        const char *hrp;
        const char *address;
    } invalid[] = {
  // BIP350 invalid addresses
        {"bc", "tc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vq5zuyut"        }, // wrong HRP
        {"bc", "bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqh2y7hd"        }, // v1, Bech32
        {"tb", "tb1z0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqglt7rf"        }, // v2, Bech32
        {"bc", "BC1S0XLXVLHEMJA6C4DQV22UAPCTQUPFHLXM9H8Z3K2E72Q4K9HCZ7VQ54WELL"        }, // v16, Bech32
        {"bc", "bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kemeawh"                            }, // v0, Bech32m
        {"tb", "tb1q0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vq24jc47"        }, // v0, Bech32m
        {"bc",
         "bc1p38j9r5y49hruaue7wxjce0updqjuyyx0kh56v8s25huc6995vvpql3jow4"              }, // invalid character
        {"bc", "BC130XLXVLHEMJA6C4DQV22UAPCTQUPFHLXM9H8Z3K2E72Q4K9HCZ7VQ7ZWS8R"        }, // version 17
        {"bc", "bc1pw5dgrnzv"                                                          }, // program of 1 byte
        {"bc",
         "bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7v8n0nx0muaewav253zgeav"}, // 41
  // bytes
        {"bc", "BC1QR508D6QEJXTDG4Y5R3ZARVARYV98GJ9P"                                  }, // version 0, 16 bytes
        {"tb", "tb1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vq47Zagq"        }, // mixed case
        {"bc",
         "bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7v07qwwzcrf"            }, // padding > 4 bits
        {"tb",
         "tb1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vpggkg4j"              }, // non-zero padding
        {"bc", "bc1gmk9yu"                                                             }, // empty data
  // BIP173
        {"bc", "bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t5"                            }, // wrong checksum
        {"tb", "tb1qrp33g0q5c5txsp9arysrx4k6zdkfs4nce4xj0gdcccefvpysxf3q0sL5k7"        }, // mixed case
    };
    uint8_t prog[40];
    size_t  prog_len;
    int     ver;

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            0,
            segwit_addr_decode(&ver, prog, &prog_len, invalid[i].hrp, invalid[i].address),
            invalid[i].address);
    }
}

void test_segwit_encode_invalid(void)
{
    uint8_t prog[41] = {0};
    char    out[128];

    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", 17, prog, 20));
    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", -1, prog, 20));
    // Version 0 needs 20 or 32 bytes.
    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", 0, prog, 16));
    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", 0, prog, 21));
    // Programs are 2 to 40 bytes.
    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", 1, prog, 1));
    TEST_ASSERT_EQUAL_INT(0, segwit_addr_encode(out, "bc", 1, prog, 41));
    TEST_ASSERT_EQUAL_INT(1, segwit_addr_encode(out, "bc", 1, prog, 2));
    TEST_ASSERT_EQUAL_INT(1, segwit_addr_encode(out, "bc", 1, prog, 40));
}

void test_segwit_round_trip(void)
{
    uint8_t prog[40];
    uint8_t decoded[40];
    char    out[128];

    for (size_t i = 0; i < sizeof(prog); i++) {
        prog[i] = (uint8_t) (i * 37 + 11);
    }
    for (int ver = 0; ver <= 16; ver++) {
        for (size_t len = 2; len <= 40; len++) {
            size_t decoded_len = 0;
            int    decoded_ver = -1;
            int    encoded     = segwit_addr_encode(out, "tb", ver, prog, len);

            if (ver == 0 && len != 20 && len != 32) {
                TEST_ASSERT_EQUAL_INT(0, encoded);
                continue;
            }
            TEST_ASSERT_EQUAL_INT(1, encoded);
            TEST_ASSERT_EQUAL_INT(
                1, segwit_addr_decode(&decoded_ver, decoded, &decoded_len, "tb", out));
            TEST_ASSERT_EQUAL_INT(ver, decoded_ver);
            TEST_ASSERT_EQUAL_UINT(len, decoded_len);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(prog, decoded, len);
        }
    }
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bech32_decode_valid);
    RUN_TEST(test_bech32m_decode_valid);
    RUN_TEST(test_bech32_decode_data_values);
    RUN_TEST(test_bech32_decode_invalid);
    RUN_TEST(test_bech32m_decode_invalid);
    RUN_TEST(test_bech32_encode_valid);
    RUN_TEST(test_bech32_encode_length_limit);
    RUN_TEST(test_bech32_encode_invalid);
    RUN_TEST(test_bech32_encode_huge_length);
    RUN_TEST(test_bech32_encode_failure_clears_output);
    RUN_TEST(test_bech32_decode_failure_clears_outputs);
    RUN_TEST(test_bech32_round_trip);
    RUN_TEST(test_segwit_decode_valid);
    RUN_TEST(test_segwit_encode_valid);
    RUN_TEST(test_segwit_decode_invalid);
    RUN_TEST(test_segwit_encode_invalid);
    RUN_TEST(test_segwit_round_trip);
    return UNITY_END();
}
