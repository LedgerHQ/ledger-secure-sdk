#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "unity.h"

#include "bip32.h"

void test_bip32_format(void)
{
    char output[30];
    bool b = false;

    b = bip32_path_format(
        (const uint32_t[5]){0x8000002C, 0x80000000, 0x80000000, 0, 0}, 5, output, sizeof(output));
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_STRING(output, "44'/0'/0'/0/0");

    b = bip32_path_format(
        (const uint32_t[5]){0x8000002C, 0x80000001, 0x80000000, 0, 0}, 5, output, sizeof(output));
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_STRING(output, "44'/1'/0'/0/0");
}

void test_bad_bip32_format(void)
{
    char output[30];
    bool b = true;

    // More than MAX_BIP32_PATH (=10)
    b = bip32_path_format(
        (const uint32_t[11]){0x8000002C, 0x80000000, 0x80000000, 0, 0, 0, 0, 0, 0, 0, 0},
        11,
        output,
        sizeof(output));
    TEST_ASSERT_FALSE(b);

    // No BIP32 path (=0)
    b = bip32_path_format(NULL, 0, output, sizeof(output));
    TEST_ASSERT_FALSE(b);
}

void test_bip32_read(void)
{
    // clang-format off
    uint8_t input[20] = {
        0x80, 0x00, 0x00, 0x2C,
        0x80, 0x00, 0x00, 0x01,
        0x80, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00
    };
    uint32_t expected[5] = {0x8000002C, 0x80000001, 0x80000000, 0, 0};
    uint32_t output[5] = {0};
    bool b = false;

    b = bip32_path_read(input, sizeof(input), output, 5);
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_MEMORY(output, expected, 5);
}

void test_bad_bip32_read(void) {
    // clang-format off
    uint8_t input[20] = {
        0x80, 0x00, 0x00, 0x2C,
        0x80, 0x00, 0x00, 0x01,
        0x80, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00
    };
    uint32_t output[10] = {0};

    // buffer too small (5 BIP32 paths instead of 10)
    TEST_ASSERT_FALSE(bip32_path_read(input, sizeof(input), output, 10));

    // No BIP32 path
    TEST_ASSERT_FALSE(bip32_path_read(input, sizeof(input), output, 0));

    // More than MAX_BIP32_PATH (=10)
    TEST_ASSERT_FALSE(bip32_path_read(input, sizeof(input), output, 20));
}

void test_bip32_format_simple(void)
{
    char output[30];
    bool b = false;

    path_bip32_t bip32 = {
        .path   = {0x8000002C, 0x80000000, 0x80000000, 0, 0},
        .length = 5,
    };
    b = bip32_path_format_simple(&bip32, output, sizeof(output));
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_STRING(output, "44'/0'/0'/0/0");

    path_bip32_t bip32_2 = {
        .path   = {0x8000002C, 0x80000001, 0x80000000, 0, 0},
        .length = 5,
    };
    b = bip32_path_format_simple(&bip32_2, output, sizeof(output));
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_STRING(output, "44'/1'/0'/0/0");

    // Single-component path
    path_bip32_t bip32_single = {
        .path   = {0x80000000},
        .length = 1,
    };
    b = bip32_path_format_simple(&bip32_single, output, sizeof(output));
    TEST_ASSERT_TRUE(b);
    TEST_ASSERT_EQUAL_STRING(output, "0'");
}

void test_bad_bip32_format_simple(void)
{
    char output[30];
    bool b = true;

    path_bip32_t bip32 = {
        .path   = {0x8000002C},
        .length = 1,
    };

    // NULL bip32
    b = bip32_path_format_simple(NULL, output, sizeof(output));
    TEST_ASSERT_FALSE(b);

    // NULL output buffer
    b = bip32_path_format_simple(&bip32, NULL, sizeof(output));
    TEST_ASSERT_FALSE(b);

    // Zero-length output buffer
    b = bip32_path_format_simple(&bip32, output, 0);
    TEST_ASSERT_FALSE(b);

    // length == 0 (rejected by bip32_path_format)
    path_bip32_t bip32_zero = {.path = {0}, .length = 0};
    b = bip32_path_format_simple(&bip32_zero, output, sizeof(output));
    TEST_ASSERT_FALSE(b);

    // length > MAX_BIP32_PATH (rejected by bip32_path_format)
    path_bip32_t bip32_too_long = {.path = {0}, .length = MAX_BIP32_PATH + 1};
    b = bip32_path_format_simple(&bip32_too_long, output, sizeof(output));
    TEST_ASSERT_FALSE(b);

    // Output buffer too small to hold the formatted string
    path_bip32_t bip32_long = {
        .path   = {0x8000002C, 0x80000000, 0x80000000, 0, 0},
        .length = 5,
    };
    char tiny[5];
    b = bip32_path_format_simple(&bip32_long, tiny, sizeof(tiny));
    TEST_ASSERT_FALSE(b);
}

void test_bip32_hardened_bit_boundary(void)
{
    const uint32_t path[] = {0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0};
    char           out[64];

    TEST_ASSERT_TRUE(bip32_path_format(path, 4, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2147483647/0'/2147483647'/0", out);
}

void test_bip32_format_longest_path(void)
{
    uint32_t path[MAX_BIP32_PATH];
    char     out[200];

    for (size_t i = 0; i < MAX_BIP32_PATH; i++) {
        path[i] = 0xFFFFFFFF;
    }

    // 10 times "2147483647'" (11 characters) and 9 separators: 119 characters, 120 with the
    // terminator.
    TEST_ASSERT_TRUE(bip32_path_format(path, MAX_BIP32_PATH, out, 120));
    TEST_ASSERT_EQUAL_UINT(119, strlen(out));

    // One byte short: the output is cleared.
    memset(out, 'x', sizeof(out));
    TEST_ASSERT_FALSE(bip32_path_format(path, MAX_BIP32_PATH, out, 119));
    for (size_t i = 0; i < 119; i++) {
        TEST_ASSERT_EQUAL_CHAR('\0', out[i]);
    }

    // One level too many.
    TEST_ASSERT_FALSE(bip32_path_format(path, MAX_BIP32_PATH + 1, out, sizeof(out)));
}

void test_bip32_format_exact_buffer(void)
{
    const uint32_t plain[]    = {0};
    const uint32_t hardened[] = {0x80000000};
    char           out[8];

    // The terminator needs a byte.
    TEST_ASSERT_TRUE(bip32_path_format(plain, 1, out, 2));
    TEST_ASSERT_EQUAL_STRING("0", out);
    TEST_ASSERT_FALSE(bip32_path_format(plain, 1, out, 1));

    TEST_ASSERT_TRUE(bip32_path_format(hardened, 1, out, 3));
    TEST_ASSERT_EQUAL_STRING("0'", out);
    memset(out, 'x', sizeof(out));
    TEST_ASSERT_FALSE(bip32_path_format(hardened, 1, out, 2));
    TEST_ASSERT_EQUAL_CHAR('\0', out[0]);
    TEST_ASSERT_EQUAL_CHAR('\0', out[1]);
}

void test_bip32_read_big_endian_values(void)
{
    const uint8_t input[] = {0xDE, 0xAD, 0xBE, 0xEF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};
    uint32_t      out[3];

    TEST_ASSERT_TRUE(bip32_path_read(input, sizeof(input), out, 3));
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEF, out[0]);
    TEST_ASSERT_EQUAL_HEX32(0x80000000, out[1]);
    TEST_ASSERT_EQUAL_HEX32(0x00000001, out[2]);
}

void test_bip32_read_input_and_output_lengths(void)
{
    uint8_t  input[4 * (MAX_BIP32_PATH + 1)] = {0};
    uint32_t out[MAX_BIP32_PATH];

    // Exactly the bytes needed, one byte less, and more than needed.
    TEST_ASSERT_TRUE(bip32_path_read(input, 20, out, 5));
    TEST_ASSERT_FALSE(bip32_path_read(input, 19, out, 5));
    TEST_ASSERT_TRUE(bip32_path_read(input, 24, out, 5));

    // The largest path, and one level more.
    TEST_ASSERT_TRUE(bip32_path_read(input, sizeof(input), out, MAX_BIP32_PATH));
    TEST_ASSERT_FALSE(bip32_path_read(input, sizeof(input), out, MAX_BIP32_PATH + 1));
    TEST_ASSERT_FALSE(bip32_path_read(input, 4 * MAX_BIP32_PATH - 1, out, MAX_BIP32_PATH));

    TEST_ASSERT_FALSE(bip32_path_read(NULL, 4, out, 1));
    TEST_ASSERT_FALSE(bip32_path_read(input, 0, out, 1));
}

void test_bip32_format_simple_invalid_parameters(void)
{
    path_bip32_t path = {.path = {0}, .length = 1};
    path_bip32_t none = {.path = {0}, .length = 0};
    char         out[8];

    TEST_ASSERT_FALSE(bip32_path_format_simple(NULL, out, sizeof(out)));
    TEST_ASSERT_FALSE(bip32_path_format_simple(&path, NULL, sizeof(out)));
    TEST_ASSERT_FALSE(bip32_path_format_simple(&path, out, 0));
    TEST_ASSERT_FALSE(bip32_path_format_simple(&none, out, sizeof(out)));
}

void test_bip32_format_truncated_output_is_an_error(void)
{
    const uint32_t number[]   = {12345};
    const uint32_t two[]      = {0x8000002C, 12345};
    char           out[16];

    // "12345" needs 6 bytes with the terminator.
    TEST_ASSERT_TRUE(bip32_path_format(number, 1, out, 6));
    TEST_ASSERT_EQUAL_STRING("12345", out);
    for (size_t size = 1; size < 6; size++) {
        memset(out, 'x', sizeof(out));
        TEST_ASSERT_FALSE(bip32_path_format(number, 1, out, size));
        for (size_t i = 0; i < size; i++) {
            TEST_ASSERT_EQUAL_CHAR('\0', out[i]);
        }
    }

    // "44'/12345" needs 10 bytes.
    TEST_ASSERT_TRUE(bip32_path_format(two, 2, out, 10));
    TEST_ASSERT_EQUAL_STRING("44'/12345", out);
    for (size_t size = 1; size < 10; size++) {
        memset(out, 'x', sizeof(out));
        TEST_ASSERT_FALSE(bip32_path_format(two, 2, out, size));
        for (size_t i = 0; i < size; i++) {
            TEST_ASSERT_EQUAL_CHAR('\0', out[i]);
        }
    }
}

void test_bip32_format_every_shorter_buffer_fails(void)
{
    const uint32_t path[] = {0x8000002C, 0x80000000, 0x80000000, 0, 0};
    char           out[32];

    // "44'/0'/0'/0/0" is 13 characters, 14 with the terminator.
    TEST_ASSERT_TRUE(bip32_path_format(path, 5, out, 14));
    TEST_ASSERT_EQUAL_STRING("44'/0'/0'/0/0", out);
    for (size_t size = 1; size < 14; size++) {
        memset(out, 'x', sizeof(out));
        TEST_ASSERT_FALSE(bip32_path_format(path, 5, out, size));
        for (size_t i = 0; i < size; i++) {
            TEST_ASSERT_EQUAL_CHAR('\0', out[i]);
        }
    }
}

void test_bip32_format_without_output(void)
{
    const uint32_t path[] = {0};
    char           out[4] = "abc";

    TEST_ASSERT_FALSE(bip32_path_format(path, 1, out, 0));
    TEST_ASSERT_FALSE(bip32_path_format(path, 1, NULL, 4));
    TEST_ASSERT_EQUAL_STRING("abc", out);
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_bip32_format);
    RUN_TEST(test_bad_bip32_format);
    RUN_TEST(test_bip32_read);
    RUN_TEST(test_bad_bip32_read);
    RUN_TEST(test_bip32_format_simple);
    RUN_TEST(test_bad_bip32_format_simple);
    RUN_TEST(test_bip32_hardened_bit_boundary);
    RUN_TEST(test_bip32_format_longest_path);
    RUN_TEST(test_bip32_format_exact_buffer);
    RUN_TEST(test_bip32_read_big_endian_values);
    RUN_TEST(test_bip32_read_input_and_output_lengths);
    RUN_TEST(test_bip32_format_simple_invalid_parameters);
    RUN_TEST(test_bip32_format_truncated_output_is_an_error);
    RUN_TEST(test_bip32_format_every_shorter_buffer_fails);
    RUN_TEST(test_bip32_format_without_output);
    return UNITY_END();
}
