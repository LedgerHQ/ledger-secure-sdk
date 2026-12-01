#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#include "base64.h"
#include "os_utils.h"

// Reference strings come from Python's base64 module.

static const base64_variant_t variants[] = {
    BASE64_STANDARD_PADDED,
    BASE64_STANDARD_UNPADDED,
    BASE64_URL_PADDED,
    BASE64_URL_UNPADDED,
};

static bool is_padded(base64_variant_t variant)
{
    return (variant == BASE64_STANDARD_PADDED) || (variant == BASE64_URL_PADDED);
}

static bool is_url(base64_variant_t variant)
{
    return (variant == BASE64_URL_PADDED) || (variant == BASE64_URL_UNPADDED);
}

static size_t encoded_len(size_t len, base64_variant_t variant)
{
    return is_padded(variant) ? BASE64_PADDED_ENCODED_LEN(len) : BASE64_UNPADDED_ENCODED_LEN(len);
}

// Strings made of characters that are the same in both alphabets (RFC 4648 section 10).
typedef struct {
    const char *plain;
    const char *padded;
    const char *unpadded;
} letters_vector_t;

static const letters_vector_t letters_vectors[] = {
    {"",       "",         ""        },
    {"f",      "Zg==",     "Zg"      },
    {"f"
     "o", "Zm8=",
     "Zm8"                           },
    {"foo",    "Zm9v",     "Zm9v"    },
    {"foob",   "Zm9vYg==", "Zm9vYg"  },
    {"fooba",  "Zm9vYmE=", "Zm9vYmE" },
    {"foobar", "Zm9vYmFy", "Zm9vYmFy"},
};

// Bytes whose encoding differs between the alphabets.
typedef struct {
    uint8_t     bytes[8];
    size_t      len;
    const char *standard_padded;
    const char *standard_unpadded;
    const char *url_padded;
    const char *url_unpadded;
} special_vector_t;

static const special_vector_t special_vectors[] = {
    {{0xfb},                         1, "+w==",     "+w",      "-w==",     "-w"     },
    {{0xfb, 0xff},                   2, "+/8=",     "+/8",     "-_8=",     "-_8"    },
    {{0xfb, 0xff, 0xbf},             3, "+/+/",     "+/+/",    "-_-_",     "-_-_"   },
    {{0xff, 0xfe, 0xfd, 0xfb, 0xef}, 5, "//79++8=", "//79++8", "__79--8=", "__79--8"},
};

static const char *special_expected(const special_vector_t *v, base64_variant_t variant)
{
    switch (variant) {
        case BASE64_STANDARD_PADDED:
            return v->standard_padded;
        case BASE64_STANDARD_UNPADDED:
            return v->standard_unpadded;
        case BASE64_URL_PADDED:
            return v->url_padded;
        default:
            return v->url_unpadded;
    }
}

static const char *all_bytes_expected(base64_variant_t variant)
{
    static const char standard_padded[]
        = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4v"
          "MDEyMzQ1Njc4OTo7PD0+P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5f"
          "YGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6e3x9fn+AgYKDhIWGh4iJiouMjY6P"
          "kJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq+wsbKztLW2t7i5uru8vb6/"
          "wMHCw8TFxsfIycrLzM3Oz9DR0tPU1dbX2Nna29zd3t/g4eLj5OXm5+jp6uvs7e7v"
          "8PHy8/T19vf4+fr7/P3+/w==";
    static const char standard_unpadded[]
        = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4v"
          "MDEyMzQ1Njc4OTo7PD0+P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5f"
          "YGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6e3x9fn+AgYKDhIWGh4iJiouMjY6P"
          "kJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq+wsbKztLW2t7i5uru8vb6/"
          "wMHCw8TFxsfIycrLzM3Oz9DR0tPU1dbX2Nna29zd3t/g4eLj5OXm5+jp6uvs7e7v"
          "8PHy8/T19vf4+fr7/P3+/w";
    static const char url_padded[]
        = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4v"
          "MDEyMzQ1Njc4OTo7PD0-P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5f"
          "YGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6e3x9fn-AgYKDhIWGh4iJiouMjY6P"
          "kJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq-wsbKztLW2t7i5uru8vb6_"
          "wMHCw8TFxsfIycrLzM3Oz9DR0tPU1dbX2Nna29zd3t_g4eLj5OXm5-jp6uvs7e7v"
          "8PHy8_T19vf4-fr7_P3-_w==";
    static const char url_unpadded[]
        = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4v"
          "MDEyMzQ1Njc4OTo7PD0-P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5f"
          "YGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6e3x9fn-AgYKDhIWGh4iJiouMjY6P"
          "kJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq-wsbKztLW2t7i5uru8vb6_"
          "wMHCw8TFxsfIycrLzM3Oz9DR0tPU1dbX2Nna29zd3t_g4eLj5OXm5-jp6uvs7e7v"
          "8PHy8_T19vf4-fr7_P3-_w";

    switch (variant) {
        case BASE64_STANDARD_PADDED:
            return standard_padded;
        case BASE64_STANDARD_UNPADDED:
            return standard_unpadded;
        case BASE64_URL_PADDED:
            return url_padded;
        default:
            return url_unpadded;
    }
}

void test_encode_letters(void)
{
    for (size_t i = 0; i < ARRAYLEN(letters_vectors); i++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            const char *expected
                = is_padded(variants[k]) ? letters_vectors[i].padded : letters_vectors[i].unpadded;
            char out[32];
            int  len = base64_encode((const uint8_t *) letters_vectors[i].plain,
                                    strlen(letters_vectors[i].plain),
                                    out,
                                    sizeof(out),
                                    variants[k]);

            TEST_ASSERT_EQUAL_INT(strlen(expected), len);
            TEST_ASSERT_EQUAL_STRING(expected, out);
        }
    }
}

void test_decode_letters(void)
{
    for (size_t i = 0; i < ARRAYLEN(letters_vectors); i++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            const char *in
                = is_padded(variants[k]) ? letters_vectors[i].padded : letters_vectors[i].unpadded;
            size_t  expected_len = strlen(letters_vectors[i].plain);
            uint8_t out[32];
            int     len = base64_decode(in, strlen(in), out, sizeof(out), variants[k]);

            TEST_ASSERT_EQUAL_INT_MESSAGE(expected_len, len, in);
            if (len > 0) {
                TEST_ASSERT_EQUAL_MEMORY(letters_vectors[i].plain, out, len);
            }
        }
    }
}

void test_encode_special(void)
{
    for (size_t i = 0; i < ARRAYLEN(special_vectors); i++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            const char *expected = special_expected(&special_vectors[i], variants[k]);
            char        out[32];
            int         len = base64_encode(
                special_vectors[i].bytes, special_vectors[i].len, out, sizeof(out), variants[k]);

            TEST_ASSERT_EQUAL_INT(strlen(expected), len);
            TEST_ASSERT_EQUAL_STRING(expected, out);
        }
    }
}

void test_decode_special(void)
{
    for (size_t i = 0; i < ARRAYLEN(special_vectors); i++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            const char *in = special_expected(&special_vectors[i], variants[k]);
            uint8_t     out[32];
            int         len = base64_decode(in, strlen(in), out, sizeof(out), variants[k]);

            TEST_ASSERT_EQUAL_INT_MESSAGE(special_vectors[i].len, len, in);
            TEST_ASSERT_EQUAL_MEMORY(special_vectors[i].bytes, out, special_vectors[i].len);
        }
    }
}

void test_each_variant_rejects_the_other_alphabet(void)
{
    uint8_t out[8];

    for (size_t k = 0; k < ARRAYLEN(variants); k++) {
        const char *own   = is_url(variants[k]) ? "-_-_" : "+/+/";
        const char *other = is_url(variants[k]) ? "+/+/" : "-_-_";

        TEST_ASSERT_EQUAL_INT(3, base64_decode(own, 4, out, sizeof(out), variants[k]));
        TEST_ASSERT_EQUAL_INT(-1, base64_decode(other, 4, out, sizeof(out), variants[k]));
    }
}

void test_all_byte_values(void)
{
    uint8_t data[256];
    uint8_t decoded[256];
    char    out[BASE64_PADDED_ENCODED_SIZE(256)];

    for (size_t i = 0; i < sizeof(data); i++) {
        data[i] = (uint8_t) i;
    }

    for (size_t k = 0; k < ARRAYLEN(variants); k++) {
        const char *expected = all_bytes_expected(variants[k]);
        int         len      = base64_encode(data, sizeof(data), out, sizeof(out), variants[k]);

        TEST_ASSERT_EQUAL_INT(strlen(expected), len);
        TEST_ASSERT_EQUAL_STRING(expected, out);
        TEST_ASSERT_EQUAL_INT(sizeof(data),
                              base64_decode(out, len, decoded, sizeof(decoded), variants[k]));
        TEST_ASSERT_EQUAL_MEMORY(data, decoded, sizeof(data));
    }
}

void test_round_trip_all_lengths(void)
{
    uint8_t data[64];
    uint8_t decoded[64];
    char    out[BASE64_PADDED_ENCODED_SIZE(64)];

    for (size_t i = 0; i < sizeof(data); i++) {
        data[i] = (uint8_t) (i * 91 + 17);
    }
    for (size_t len = 0; len <= sizeof(data); len++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            int enc = base64_encode(data, len, out, sizeof(out), variants[k]);

            TEST_ASSERT_EQUAL_INT(encoded_len(len, variants[k]), enc);
            TEST_ASSERT_EQUAL_INT(len,
                                  base64_decode(out, enc, decoded, sizeof(decoded), variants[k]));
            if (len > 0) {
                TEST_ASSERT_EQUAL_MEMORY(data, decoded, len);
            }
        }
    }
}

void test_padding_is_only_added_by_padded_variants(void)
{
    const uint8_t data[] = {'f'};
    char          out[8];

    TEST_ASSERT_EQUAL_INT(4, base64_encode(data, 1, out, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_STRING("Zg==", out);
    TEST_ASSERT_EQUAL_INT(2, base64_encode(data, 1, out, sizeof(out), BASE64_STANDARD_UNPADDED));
    TEST_ASSERT_EQUAL_STRING("Zg", out);
    TEST_ASSERT_EQUAL_INT(4, base64_encode(data, 1, out, sizeof(out), BASE64_URL_PADDED));
    TEST_ASSERT_EQUAL_STRING("Zg==", out);
    TEST_ASSERT_EQUAL_INT(2, base64_encode(data, 1, out, sizeof(out), BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_STRING("Zg", out);
}

void test_encode_output_too_small(void)
{
    const uint8_t data[] = {'f'};
    char          out[8];

    // "Zg==" needs 5 bytes with the terminator, "Zg" needs 3.
    TEST_ASSERT_EQUAL_INT(4, base64_encode(data, 1, out, 5, BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, out, 4, BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(2, base64_encode(data, 1, out, 3, BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, out, 2, BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, out, 0, BASE64_STANDARD_PADDED));

    // Empty input still needs room for the terminator.
    for (size_t k = 0; k < ARRAYLEN(variants); k++) {
        TEST_ASSERT_EQUAL_INT(0, base64_encode(data, 0, out, 1, variants[k]));
        TEST_ASSERT_EQUAL_STRING("", out);
        TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 0, out, 0, variants[k]));
    }
}

void test_null_and_invalid_variant(void)
{
    const uint8_t data[] = {1};
    char          out[8];
    uint8_t       decoded[8];

    TEST_ASSERT_EQUAL_INT(-1, base64_encode(NULL, 1, out, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, NULL, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(0, base64_encode(NULL, 0, out, sizeof(out), BASE64_STANDARD_PADDED));

    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, out, sizeof(out), (base64_variant_t) 4));
    TEST_ASSERT_EQUAL_INT(-1, base64_encode(data, 1, out, sizeof(out), (base64_variant_t) -1));
    TEST_ASSERT_EQUAL_INT(-1,
                          base64_decode("AA==", 4, decoded, sizeof(decoded), (base64_variant_t) 4));
    TEST_ASSERT_EQUAL_INT(0, base64_decode("", 0, decoded, sizeof(decoded), BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("", 0, decoded, sizeof(decoded), (base64_variant_t) 4));
}

void test_decode_failure_clears_output(void)
{
    uint8_t out[16];

    // The first group is valid, the second one is not.
    memset(out, 0xAA, sizeof(out));
    TEST_ASSERT_EQUAL_INT(-1,
                          base64_decode("Zm9vZm9!", 8, out, sizeof(out), BASE64_STANDARD_PADDED));
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT8(0, out[i]);
    }
    TEST_ASSERT_EQUAL_UINT8(0xAA, out[3]);

    // Non-zero trailing bits in the last group.
    memset(out, 0xAA, sizeof(out));
    TEST_ASSERT_EQUAL_INT(-1,
                          base64_decode("Zm9vYh==", 8, out, sizeof(out), BASE64_STANDARD_PADDED));
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT8(0, out[i]);
    }
}

void test_decode_invalid_characters(void)
{
    // Each string is a whole group of 4, so only the character is at fault.
    const char *invalid[] = {"Zm9\n",
                             "Zm 9",
                             "Zm9\xff",
                             "Zm\x80"
                             "A",
                             "Zm9!",
                             "Zm=9"};
    uint8_t     out[16];

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        for (size_t k = 0; k < ARRAYLEN(variants); k++) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(
                -1,
                base64_decode(invalid[i], strlen(invalid[i]), out, sizeof(out), variants[k]),
                invalid[i]);
        }
    }
}

void test_decode_padded_requires_exact_padding(void)
{
    const char *invalid[]
        = {"Zg", "Zg=", "Zg===", "Zm8", "Z", "Zm9vZg", "=", "====", "Zg=A", "Z=g="};
    uint8_t out[16];

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            -1,
            base64_decode(invalid[i], strlen(invalid[i]), out, sizeof(out), BASE64_STANDARD_PADDED),
            invalid[i]);
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            -1,
            base64_decode(invalid[i], strlen(invalid[i]), out, sizeof(out), BASE64_URL_PADDED),
            invalid[i]);
    }
}

void test_decode_unpadded_forbids_padding_and_bad_length(void)
{
    const char *invalid[] = {"Zg==", "Zm8=", "Z", "Zm9vY", "Zm9vZ=", "="};
    uint8_t     out[16];

    for (size_t i = 0; i < ARRAYLEN(invalid); i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            -1,
            base64_decode(
                invalid[i], strlen(invalid[i]), out, sizeof(out), BASE64_STANDARD_UNPADDED),
            invalid[i]);
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            -1,
            base64_decode(invalid[i], strlen(invalid[i]), out, sizeof(out), BASE64_URL_UNPADDED),
            invalid[i]);
    }
    TEST_ASSERT_EQUAL_INT(1, base64_decode("Zg", 2, out, sizeof(out), BASE64_STANDARD_UNPADDED));
    TEST_ASSERT_EQUAL_INT(2, base64_decode("Zm8", 3, out, sizeof(out), BASE64_URL_UNPADDED));
}

void test_decode_non_canonical_trailing_bits(void)
{
    uint8_t out[16];

    // The trailing bits are not zero: these strings would decode like "Zg==" and "Zm8=".
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zh==", 4, out, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9=", 4, out, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zh==", 4, out, sizeof(out), BASE64_URL_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9=", 4, out, sizeof(out), BASE64_URL_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zh", 2, out, sizeof(out), BASE64_STANDARD_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9", 3, out, sizeof(out), BASE64_STANDARD_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zh", 2, out, sizeof(out), BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9", 3, out, sizeof(out), BASE64_URL_UNPADDED));
}

void test_decode_output_too_small(void)
{
    uint8_t out[8];

    TEST_ASSERT_EQUAL_INT(6, base64_decode("Zm9vYmFy", 8, out, 6, BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9vYmFy", 8, out, 5, BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9vYg", 6, out, 3, BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(4, base64_decode("Zm9vYg", 6, out, 4, BASE64_URL_UNPADDED));
    TEST_ASSERT_EQUAL_INT(4, base64_decode("Zm9vYg==", 8, out, 4, BASE64_URL_PADDED));
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9vYg==", 8, out, 3, BASE64_STANDARD_PADDED));
}

void test_decode_empty_and_null(void)
{
    uint8_t out[8];

    for (size_t k = 0; k < ARRAYLEN(variants); k++) {
        TEST_ASSERT_EQUAL_INT(0, base64_decode("", 0, out, sizeof(out), variants[k]));
        TEST_ASSERT_EQUAL_INT(0, base64_decode(NULL, 0, NULL, 0, variants[k]));
        TEST_ASSERT_EQUAL_INT(-1, base64_decode(NULL, 4, out, sizeof(out), variants[k]));
        TEST_ASSERT_EQUAL_INT(-1, base64_decode("Zm9v", 4, NULL, 3, variants[k]));
    }
}

void test_decode_does_not_need_terminator(void)
{
    // Only the first 4 characters are read.
    const char in[] = {'Z', 'm', '9', 'v', '!', '!'};
    uint8_t    out[8];

    TEST_ASSERT_EQUAL_INT(3, base64_decode(in, 4, out, sizeof(out), BASE64_STANDARD_PADDED));
    TEST_ASSERT_EQUAL_MEMORY("foo", out, 3);
}

void test_size_macros(void)
{
    TEST_ASSERT_EQUAL_UINT(0, BASE64_PADDED_ENCODED_LEN(0));
    TEST_ASSERT_EQUAL_UINT(4, BASE64_PADDED_ENCODED_LEN(1));
    TEST_ASSERT_EQUAL_UINT(4, BASE64_PADDED_ENCODED_LEN(3));
    TEST_ASSERT_EQUAL_UINT(8, BASE64_PADDED_ENCODED_LEN(4));
    TEST_ASSERT_EQUAL_UINT(0, BASE64_UNPADDED_ENCODED_LEN(0));
    TEST_ASSERT_EQUAL_UINT(2, BASE64_UNPADDED_ENCODED_LEN(1));
    TEST_ASSERT_EQUAL_UINT(3, BASE64_UNPADDED_ENCODED_LEN(2));
    TEST_ASSERT_EQUAL_UINT(4, BASE64_UNPADDED_ENCODED_LEN(3));
    TEST_ASSERT_EQUAL_UINT(5, BASE64_PADDED_ENCODED_SIZE(3));
    TEST_ASSERT_EQUAL_UINT(3, BASE64_UNPADDED_ENCODED_SIZE(1));
    TEST_ASSERT_EQUAL_UINT(6, BASE64_DECODED_MAX_LEN(8));
    TEST_ASSERT_EQUAL_UINT(6, BASE64_DECODED_MAX_LEN(6));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_encode_letters);
    RUN_TEST(test_decode_letters);
    RUN_TEST(test_encode_special);
    RUN_TEST(test_decode_special);
    RUN_TEST(test_each_variant_rejects_the_other_alphabet);
    RUN_TEST(test_all_byte_values);
    RUN_TEST(test_round_trip_all_lengths);
    RUN_TEST(test_padding_is_only_added_by_padded_variants);
    RUN_TEST(test_encode_output_too_small);
    RUN_TEST(test_null_and_invalid_variant);
    RUN_TEST(test_decode_invalid_characters);
    RUN_TEST(test_decode_failure_clears_output);
    RUN_TEST(test_decode_padded_requires_exact_padding);
    RUN_TEST(test_decode_unpadded_forbids_padding_and_bad_length);
    RUN_TEST(test_decode_non_canonical_trailing_bits);
    RUN_TEST(test_decode_output_too_small);
    RUN_TEST(test_decode_empty_and_null);
    RUN_TEST(test_decode_does_not_need_terminator);
    RUN_TEST(test_size_macros);
    return UNITY_END();
}
