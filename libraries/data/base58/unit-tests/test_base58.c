#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "base58.h"
#include "os_utils.h"

void test_base58(void)
{
    const char in[]           = "USm3fpXnKG5EUBx2ndxBDMPVciP5hGey2Jh4NDv6gmeo1LkMeiKrLJUUBk6Z";
    const char expected_out[] = "The quick brown fox jumps over the lazy dog.";
    uint8_t    out[100]       = {0};
    int        out_len        = base58_decode(in, sizeof(in) - 1, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT(out_len, strlen(expected_out));
    TEST_ASSERT_EQUAL_STRING((char *) out, expected_out);

    const char in2[]           = "The quick brown fox jumps over the lazy dog.";
    const char expected_out2[] = "USm3fpXnKG5EUBx2ndxBDMPVciP5hGey2Jh4NDv6gmeo1LkMeiKrLJUUBk6Z";
    char       out2[100]       = {0};
    int        out_len2 = base58_encode((uint8_t *) in2, sizeof(in2) - 1, out2, sizeof(out2));
    TEST_ASSERT_EQUAL_INT(out_len2, strlen(expected_out2));
    TEST_ASSERT_EQUAL_STRING((char *) out2, expected_out2);
}

// Reference strings come from Python, checked against an independent implementation.
typedef struct {
    const char *hex;
    const char *base58;
} vector_t;

// clang-format off
static const vector_t vectors[] = {
    {"", ""},
    {"00", "1"},
    {"0000", "11"},
    {"0001", "12"},
    {"01", "2"},
    {"ff", "5Q"},
    {"0100", "5R"},
    {"00000000010203", "1111Ldp"},
    {"48656c6c6f20576f726c6421", "2NEpo7TZRRrLZSi2U"},
    {"54686520717569636b2062726f776e20666f78206a756d7073206f76657220746865206c617a7920646f672e", "USm3fpXnKG5EUBx2ndxBDMPVciP5hGey2Jh4NDv6gmeo1LkMeiKrLJUUBk6Z"},
    {"0062e907b15cbf27d5425399ebf6f0fb50ebb88f18c29b7d93", "1A1zP1eP5QGefi2DMPTfTL5SLmv7DivfNa"},
    {"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f", "1GMkH3brNXiNNs1tiFZHu4yZSRrzJwxi5wB9bHFtMinfCXNnR1adh8Vo8NTheK4evneedH4qmvjeqcBBNAefgS"},
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", "JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFG"},
    {"0000000000000000000000000000000000000000", "11111111111111111111"},
    {"00000000006469661562e6cfb49385e6d6913506fa6df025e7", "111112Q8uwtsBKLjiDHLkvZux8ZiVb5rE"},
    {"c0bc1f33449a115e969e587c265167e5404243740f868032f589aacc41928368ec6574e82f5a2cfc98a4e4f883fa402041167711921e1369233f18fb1c8ff8a9a11eb024424b6868bed334f94d686e0d1649", "hv7UDVHgBVHys5etAY2DSHp7H3uJe1JDJ2qqR5HNA8f8K5YT6nTQ1wngCZwR2au8a18yXFfeu9M2DopdVpZWAekQE8GoK5ve7H3smKzHNMvCKL3A"},
    {"1cb8d6beff2cbb1bcbccead62aaf3e68c1413e55c13b126a37c8799dec1fc51953", "9XsQKMapxQQhjBfdYewf9ZM5gjAB86SKxUCjQri95kFjY"},
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", "cV5GFKqAEHzMpSVgxZNfnSshMAWUKwrMGf7BnfGWecLnGSp8Cn8oe2cL1MVVzKbcBrcupnZxW6KLJ2w3TekHrEkszJr9VVSdZ6yMmEH7RNgR4M1jkykBM6M5hKjdDCZw2rGU8b5inXoL2kQswFLG9XCHYBS9vSGcmY7Q"},
    {"000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000", "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"},
    {"0000ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", "112peExC7vg4UVUNwKFvm7MdQa46wWDARqs3eVJS2CBBaPZbPmHU7f3Ex3CRPuHGVDNrLGJbdpXpJ87EmuqyvrWVjVXxwsRE3VUQusKfjLNLZgeAaSCtpTymQsjHWZ3PAGEBnh9r74bzenyJX2oDQ13BbHgEQQjxxcVt"},
};
// clang-format on

static size_t from_hex(const char *hex, uint8_t *out)
{
    size_t len = strlen(hex) / 2;

    for (size_t i = 0; i < len; i++) {
        unsigned int byte;
        sscanf(hex + 2 * i, "%2x", &byte);
        out[i] = (uint8_t) byte;
    }
    return len;
}

void test_encode_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        uint8_t data[128];
        char    out[200];
        size_t  len     = from_hex(vectors[i].hex, data);
        int     written = base58_encode(data, len, out, sizeof(out));

        TEST_ASSERT_EQUAL_INT_MESSAGE(strlen(vectors[i].base58), written, vectors[i].base58);
        if (written > 0) {
            TEST_ASSERT_EQUAL_MEMORY(vectors[i].base58, out, written);
        }
    }
}

void test_decode_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        uint8_t expected[128];
        uint8_t out[200];
        size_t  len     = from_hex(vectors[i].hex, expected);
        size_t  str_len = strlen(vectors[i].base58);
        int     decoded = base58_decode(vectors[i].base58, str_len, out, sizeof(out));

        // The decoder refuses strings of less than 2 characters.
        if (str_len < 2) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(-1, decoded, vectors[i].base58);
            continue;
        }
        TEST_ASSERT_EQUAL_INT_MESSAGE(len, decoded, vectors[i].base58);
        TEST_ASSERT_EQUAL_MEMORY(expected, out, len);
    }
}

void test_leading_zero_bytes_are_leading_ones(void)
{
    for (size_t zeros = 0; zeros <= 10; zeros++) {
        uint8_t data[16] = {0};
        uint8_t decoded[16];
        char    out[40];

        data[zeros]     = 1;
        data[zeros + 1] = 2;
        data[zeros + 2] = 3;
        size_t len      = zeros + 3;

        int written = base58_encode(data, len, out, sizeof(out));
        TEST_ASSERT_TRUE(written > 0);
        for (size_t i = 0; i < zeros; i++) {
            TEST_ASSERT_EQUAL_CHAR('1', out[i]);
        }
        TEST_ASSERT_NOT_EQUAL('1', out[zeros]);

        TEST_ASSERT_EQUAL_INT(len, base58_decode(out, (size_t) written, decoded, sizeof(decoded)));
        TEST_ASSERT_EQUAL_MEMORY(data, decoded, len);
    }
}

void test_round_trip_all_lengths(void)
{
    // From 2 bytes: any shorter input can give a string the decoder refuses.
    for (size_t len = 2; len <= MAX_ENC_INPUT_SIZE; len++) {
        for (int leading = 0; leading < 3; leading++) {
            uint8_t data[MAX_ENC_INPUT_SIZE];
            uint8_t decoded[MAX_DEC_INPUT_SIZE];
            char    out[MAX_DEC_INPUT_SIZE + 4];

            for (size_t i = 0; i < len; i++) {
                data[i] = (uint8_t) (i * 37 + len);
            }
            for (int i = 0; i < leading && (size_t) i < len - 1; i++) {
                data[i] = 0;
            }

            int written = base58_encode(data, len, out, sizeof(out));
            TEST_ASSERT_TRUE(written >= 2);
            TEST_ASSERT_EQUAL_INT(len,
                                  base58_decode(out, (size_t) written, decoded, sizeof(decoded)));
            TEST_ASSERT_EQUAL_MEMORY(data, decoded, len);
        }
    }
}

void test_single_byte_gives_a_string_the_decoder_refuses(void)
{
    const uint8_t zero[] = {0x00};
    const uint8_t one[]  = {0x01};
    char          out[8];
    uint8_t       decoded[8];

    TEST_ASSERT_EQUAL_INT(1, base58_encode(zero, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_CHAR('1', out[0]);
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("1", 1, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_INT(1, base58_encode(one, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_CHAR('2', out[0]);
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("2", 1, decoded, sizeof(decoded)));
}

void test_empty_input(void)
{
    uint8_t decoded[8];
    char    out[8];

    TEST_ASSERT_EQUAL_INT(0, base58_encode((const uint8_t *) "", 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("", 0, decoded, sizeof(decoded)));
}

void test_decode_invalid_characters(void)
{
    // 0, O, I and l are not in the alphabet; neither are the other symbols.
    const char *invalid[] = {"0abc",
                             "Oabc",
                             "Iabc",
                             "labc",
                             "abc0",
                             "abcO",
                             "abcI",
                             "abcl",
                             "ab+c",
                             "ab/c",
                             "ab c",
                             "ab=c",
                             "ab-c",
                             "ab\xff"
                             "c",
                             "\x80"
                             "abc"};
    uint8_t     out[16];

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            -1, base58_decode(invalid[i], strlen(invalid[i]), out, sizeof(out)), invalid[i]);
    }
}

void test_input_length_limits(void)
{
    uint8_t data[MAX_ENC_INPUT_SIZE + 1];
    uint8_t decoded[MAX_DEC_INPUT_SIZE + 8];
    char    out[MAX_DEC_INPUT_SIZE + 8];

    memset(data, 0xFF, sizeof(data));

    // The largest input encodes to the largest string the decoder accepts.
    int written = base58_encode(data, MAX_ENC_INPUT_SIZE, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT(MAX_DEC_INPUT_SIZE, written);
    TEST_ASSERT_EQUAL_INT(MAX_ENC_INPUT_SIZE,
                          base58_decode(out, (size_t) written, decoded, sizeof(decoded)));

    TEST_ASSERT_EQUAL_INT(-1, base58_encode(data, MAX_ENC_INPUT_SIZE + 1, out, sizeof(out)));

    memset(out, '2', sizeof(out));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode(out, MAX_DEC_INPUT_SIZE + 1, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode(out, 1, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode(out, 0, decoded, sizeof(decoded)));
}

void test_output_buffer_sizes(void)
{
    // "Hello World!" is 12 bytes, 17 characters.
    const uint8_t data[] = "Hello World!";
    char          out[32];
    uint8_t       decoded[32];

    TEST_ASSERT_EQUAL_INT(17, base58_encode(data, 12, out, 17));
    TEST_ASSERT_EQUAL_INT(-1, base58_encode(data, 12, out, 16));
    TEST_ASSERT_EQUAL_INT(-1, base58_encode(data, 12, out, 0));

    TEST_ASSERT_EQUAL_INT(12, base58_decode("2NEpo7TZRRrLZSi2U", 17, decoded, 12));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("2NEpo7TZRRrLZSi2U", 17, decoded, 11));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("2NEpo7TZRRrLZSi2U", 17, decoded, 0));

    // Leading ones count as bytes too.
    TEST_ASSERT_EQUAL_INT(3,
                          base58_decode("11"
                                        "2",
                                        3,
                                        decoded,
                                        3));
    TEST_ASSERT_EQUAL_INT(-1, base58_decode("112", 3, decoded, 2));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_base58);
    RUN_TEST(test_encode_vectors);
    RUN_TEST(test_decode_vectors);
    RUN_TEST(test_leading_zero_bytes_are_leading_ones);
    RUN_TEST(test_round_trip_all_lengths);
    RUN_TEST(test_single_byte_gives_a_string_the_decoder_refuses);
    RUN_TEST(test_empty_input);
    RUN_TEST(test_decode_invalid_characters);
    RUN_TEST(test_input_length_limits);
    RUN_TEST(test_output_buffer_sizes);
    return UNITY_END();
}
