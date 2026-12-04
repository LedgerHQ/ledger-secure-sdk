#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"

#include "rlp_encoder.h"
#include "os_utils.h"

typedef struct {
    const char *input;
    const char *expected;
} bytes_case_t;

typedef struct {
    uint64_t    length;
    const char *header;
} length_case_t;

typedef struct {
    uint64_t    value;
    const char *expected;
} uint_case_t;

// clang-format off
static const bytes_case_t bytes_cases[] = {
    {"", "80"},
    {"00", "00"},
    {"01", "01"},
    {"7f", "7f"},
    {"80", "8180"},
    {"ff", "81ff"},
    {"0000", "820000"},
    {"646f67", "83646f67"},
    {"0001", "820001"},
    {"8100", "828100"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f76", "b6030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f76"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d", "b7030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d84", "b838030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d84"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b", "b839030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8", "b864030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5", "b8ff030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc", "b90100030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc"},
    {"030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930", "b9012c030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930373e454c535a61686f767d848b9299a0a7aeb5bcc3cad1d8dfe6edf4fb020910171e252c333a41484f565d646b727980878e959ca3aab1b8bfc6cdd4dbe2e9f0f7fe050c131a21282f363d444b525960676e757c838a91989fa6adb4bbc2c9d0d7dee5ecf3fa01080f161d242b323940474e555c636a71787f868d949ba2a9b0b7bec5ccd3dae1e8eff6fd040b121920272e353c434a51585f666d747b828990979ea5acb3bac1c8cfd6dde4ebf2f900070e151c232a31383f464d545b626970777e858c939aa1a8afb6bdc4cbd2d9e0e7eef5fc030a11181f262d343b424950575e656c737a81888f969da4abb2b9c0c7ced5dce3eaf1f8ff060d141b222930"},
};

static const length_case_t big_string_cases[] = {
    {255, "b8ff"},
    {256, "b90100"},
    {1000, "b903e8"},
    {65535, "b9ffff"},
    {65536, "ba010000"},
    {70000, "ba011170"},
};

static const uint_case_t uint64_cases[] = {
    {0ULL, "80"},
    {1ULL, "01"},
    {55ULL, "37"},
    {127ULL, "7f"},
    {128ULL, "8180"},
    {255ULL, "81ff"},
    {256ULL, "820100"},
    {1000ULL, "8203e8"},
    {65535ULL, "82ffff"},
    {65536ULL, "83010000"},
    {16777215ULL, "83ffffff"},
    {16777216ULL, "8401000000"},
    {4294967295ULL, "84ffffffff"},
    {4294967296ULL, "850100000000"},
    {72057594037927936ULL, "880100000000000000"},
    {9223372036854775808ULL, "888000000000000000"},
    {18446744073709551615ULL, "88ffffffffffffffff"},
};

static const bytes_case_t uint_bytes_cases[] = {
    {"", "80"},
    {"00", "80"},
    {"0000", "80"},
    {"0001", "01"},
    {"00ff", "81ff"},
    {"0100", "820100"},
    {"000080", "8180"},
    {"0000000000000000000000000000000000000000000000000000000000000000", "80"},
    {"0000000000000000ffffffffffffffffffffffffffffffffffffffffffffffff", "98ffffffffffffffffffffffffffffffffffffffffffffffff"},
};

static const length_case_t list_cases[] = {
    {0ULL, "c0"},
    {1ULL, "c1"},
    {2ULL, "c2"},
    {54ULL, "f6"},
    {55ULL, "f7"},
    {56ULL, "f838"},
    {57ULL, "f839"},
    {255ULL, "f8ff"},
    {256ULL, "f90100"},
    {65535ULL, "f9ffff"},
    {65536ULL, "fa010000"},
    {16777216ULL, "fb01000000"},
    {4294967295ULL, "fbffffffff"},
};
// clang-format on

static size_t from_hex(const char *hex, uint8_t *out)
{
    size_t n = strlen(hex) / 2;

    for (size_t i = 0; i < n; i++) {
        unsigned int b;
        char         pair[3] = {hex[2 * i], hex[2 * i + 1], '\0'};

        b      = (unsigned int) strtoul(pair, NULL, 16);
        out[i] = (uint8_t) b;
    }
    return n;
}

// Encode into an exact-size heap buffer, so any overrun is caught by the sanitizers.
static void check_encoding(int (*encode)(const uint8_t *, size_t, uint8_t *, size_t),
                           const char *input_hex,
                           const char *expected_hex)
{
    uint8_t  input[512];
    uint8_t  expected[600];
    size_t   in_len  = from_hex(input_hex, input);
    size_t   exp_len = from_hex(expected_hex, expected);
    uint8_t *out     = malloc(exp_len > 0 ? exp_len : 1);

    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_INT((int) exp_len, encode(input, in_len, out, exp_len));
    if (exp_len > 0) {
        TEST_ASSERT_EQUAL_MEMORY(expected, out, exp_len);
    }
    free(out);
}

void test_encode_bytes_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(bytes_cases); i++) {
        check_encoding(rlp_encode_bytes, bytes_cases[i].input, bytes_cases[i].expected);
    }
}

void test_bytes_encoded_len(void)
{
    for (size_t i = 0; i < ARRAYLEN(bytes_cases); i++) {
        uint8_t input[512];
        size_t  in_len = from_hex(bytes_cases[i].input, input);

        TEST_ASSERT_EQUAL_UINT32(strlen(bytes_cases[i].expected) / 2,
                                 rlp_bytes_encoded_len(input, in_len));
    }
}

void test_encode_bytes_buffer_too_small(void)
{
    for (size_t i = 0; i < ARRAYLEN(bytes_cases); i++) {
        uint8_t input[512];
        uint8_t out[600];
        size_t  in_len  = from_hex(bytes_cases[i].input, input);
        size_t  exp_len = strlen(bytes_cases[i].expected) / 2;

        memset(out, 0xAA, sizeof(out));
        TEST_ASSERT_EQUAL_INT(-1, rlp_encode_bytes(input, in_len, out, exp_len - 1));
        for (size_t j = 0; j < sizeof(out); j++) {
            TEST_ASSERT_EQUAL_HEX8(0xAA, out[j]);
        }
    }
}

void test_encode_bytes_in_place(void)
{
    uint8_t buf[64];
    size_t  payload_len = 40;

    for (size_t i = 0; i < payload_len; i++) {
        buf[8 + i] = (uint8_t) (0x80 + i);
    }
    // Payload already sits where the encoding will put it: only the header is written.
    TEST_ASSERT_EQUAL_INT(1 + 40,
                          rlp_encode_bytes(buf + 8, payload_len, buf + 8 - 1, sizeof(buf) - 7));
    TEST_ASSERT_EQUAL_HEX8(0x80 + 40, buf[7]);
    for (size_t i = 0; i < payload_len; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x80 + i, buf[8 + i]);
    }
}

void test_encode_bytes_overlapping_header(void)
{
    uint8_t buf[64];
    uint8_t expected[2 + 56];

    // The 2-byte header overwrites the first byte of the input.
    for (size_t i = 0; i < 56; i++) {
        buf[1 + i]      = (uint8_t) (0x80 + i);
        expected[2 + i] = (uint8_t) (0x80 + i);
    }
    expected[0] = 0xb8;
    expected[1] = 56;
    TEST_ASSERT_EQUAL_INT(2 + 56, rlp_encode_bytes(buf + 1, 56, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_MEMORY(expected, buf, sizeof(expected));

    // Output after the input.
    for (size_t i = 0; i < 56; i++) {
        buf[i] = (uint8_t) (0x80 + i);
    }
    TEST_ASSERT_EQUAL_INT(2 + 56, rlp_encode_bytes(buf, 56, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_MEMORY(expected, buf, sizeof(expected));
}

void test_encode_long_strings(void)
{
    for (size_t i = 0; i < ARRAYLEN(big_string_cases); i++) {
        size_t   len = (size_t) big_string_cases[i].length;
        uint8_t  header[8];
        size_t   hdr_len = from_hex(big_string_cases[i].header, header);
        uint8_t *data    = malloc(len);
        uint8_t *out     = malloc(hdr_len + len);

        TEST_ASSERT_NOT_NULL(data);
        TEST_ASSERT_NOT_NULL(out);
        memset(data, 0x80, len);
        TEST_ASSERT_EQUAL_INT((int) (hdr_len + len),
                              rlp_encode_bytes(data, len, out, hdr_len + len));
        if (hdr_len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(header, out, hdr_len);
        }
        if (len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(data, out + hdr_len, len);
        }
        free(data);
        free(out);
    }
}

void test_encode_bytes_invalid_parameters(void)
{
    uint8_t out[8];
    uint8_t one = 0x01;

    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_bytes(NULL, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_bytes(&one, 1, NULL, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_bytes(&one, 1, out, 0));
    // An empty string needs no data pointer.
    TEST_ASSERT_EQUAL_INT(1, rlp_encode_bytes(NULL, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_HEX8(0x80, out[0]);
}

void test_encode_bytes_length_over_32_bits(void)
{
    if (sizeof(size_t) > 4) {
        uint8_t out[8];
        uint8_t one = 0;

        TEST_ASSERT_EQUAL_INT(-1,
                              rlp_encode_bytes(&one, (size_t) 0x100000000ULL, out, sizeof(out)));
        TEST_ASSERT_EQUAL_UINT32(0, rlp_bytes_encoded_len(&one, (size_t) 0x100000000ULL));
        TEST_ASSERT_EQUAL_INT(-1,
                              rlp_encode_list_header((size_t) 0x100000000ULL, out, sizeof(out)));
        TEST_ASSERT_EQUAL_UINT32(0, rlp_list_header_len((size_t) 0x100000000ULL));
    }
    else {
        TEST_IGNORE_MESSAGE("size_t is 32 bits");
    }
}

void test_encode_bytes_length_near_size_max(void)
{
    uint8_t out[8];
    uint8_t one = 0;

    // The encoded length would wrap around SIZE_MAX.
    for (size_t len = SIZE_MAX - 4; len != 0; len++) {
        TEST_ASSERT_EQUAL_UINT32(0, rlp_bytes_encoded_len(&one, len));
        TEST_ASSERT_EQUAL_INT(-1, rlp_encode_bytes(&one, len, out, sizeof(out)));
    }
}

void test_encode_uint64(void)
{
    for (size_t i = 0; i < ARRAYLEN(uint64_cases); i++) {
        uint8_t  expected[16];
        size_t   exp_len = from_hex(uint64_cases[i].expected, expected);
        uint8_t *out     = malloc(exp_len);

        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_INT((int) exp_len,
                              rlp_encode_uint64(uint64_cases[i].value, out, exp_len));
        if (exp_len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(expected, out, exp_len);
        }
        TEST_ASSERT_EQUAL_INT(-1, rlp_encode_uint64(uint64_cases[i].value, out, exp_len - 1));
        free(out);
    }
}

void test_encode_uint_strips_leading_zeros(void)
{
    for (size_t i = 0; i < ARRAYLEN(uint_bytes_cases); i++) {
        check_encoding(rlp_encode_uint, uint_bytes_cases[i].input, uint_bytes_cases[i].expected);
    }
}

void test_encode_uint_invalid_parameters(void)
{
    uint8_t out[4];

    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_uint(NULL, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(1, rlp_encode_uint(NULL, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_HEX8(0x80, out[0]);
    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_uint64(1, NULL, 4));
}

void test_encode_list_header(void)
{
    for (size_t i = 0; i < ARRAYLEN(list_cases); i++) {
        uint8_t  expected[8];
        size_t   exp_len = from_hex(list_cases[i].header, expected);
        uint8_t *out     = malloc(exp_len);

        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_UINT32(exp_len, rlp_list_header_len((size_t) list_cases[i].length));
        TEST_ASSERT_EQUAL_INT((int) exp_len,
                              rlp_encode_list_header((size_t) list_cases[i].length, out, exp_len));
        if (exp_len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(expected, out, exp_len);
        }
        TEST_ASSERT_EQUAL_INT(
            -1, rlp_encode_list_header((size_t) list_cases[i].length, out, exp_len - 1));
        free(out);
    }
    TEST_ASSERT_EQUAL_INT(-1, rlp_encode_list_header(1, NULL, 4));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_encode_bytes_vectors);
    RUN_TEST(test_bytes_encoded_len);
    RUN_TEST(test_encode_bytes_buffer_too_small);
    RUN_TEST(test_encode_bytes_in_place);
    RUN_TEST(test_encode_bytes_overlapping_header);
    RUN_TEST(test_encode_long_strings);
    RUN_TEST(test_encode_bytes_invalid_parameters);
    RUN_TEST(test_encode_bytes_length_over_32_bits);
    RUN_TEST(test_encode_bytes_length_near_size_max);
    RUN_TEST(test_encode_uint64);
    RUN_TEST(test_encode_uint_strips_leading_zeros);
    RUN_TEST(test_encode_uint_invalid_parameters);
    RUN_TEST(test_encode_list_header);
    return UNITY_END();
}
