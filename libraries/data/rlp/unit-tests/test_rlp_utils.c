#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#include "rlp_utils.h"

typedef struct {
    uint32_t field_length;
    uint32_t offset;
    bool     list;
} rlp_header_t;

static bool decode(const uint8_t *buffer, uint32_t buffer_len, rlp_header_t *h)
{
    return rlp_decode_length(buffer, buffer_len, &h->field_length, &h->offset, &h->list);
}

static void assert_header(const uint8_t *buffer,
                          uint32_t       buffer_len,
                          uint32_t       exp_offset,
                          uint32_t       exp_length,
                          bool           exp_list)
{
    rlp_header_t h = {0};

    TEST_ASSERT_TRUE(decode(buffer, buffer_len, &h));
    TEST_ASSERT_EQUAL_UINT32(exp_offset, h.offset);
    TEST_ASSERT_EQUAL_UINT32(exp_length, h.field_length);
    TEST_ASSERT_EQUAL(exp_list, h.list);
}

void test_decode_single_byte(void)
{
    const uint8_t zero[] = {0x00};
    const uint8_t max[]  = {0x7f};

    assert_header(zero, sizeof(zero), 0, 1, false);
    assert_header(max, sizeof(max), 0, 1, false);
}

void test_decode_short_string(void)
{
    const uint8_t empty[] = {0x80};
    const uint8_t dog[]   = {0x83, 'd', 'o', 'g'};
    const uint8_t max[]   = {0xb7};

    assert_header(empty, sizeof(empty), 1, 0, false);
    assert_header(dog, sizeof(dog), 1, 3, false);
    assert_header(max, sizeof(max), 1, 55, false);
}

void test_decode_short_list(void)
{
    const uint8_t empty[]    = {0xc0};
    const uint8_t cat_dog[]  = {0xc8, 0x83, 'c', 'a', 't', 0x83, 'd', 'o', 'g'};
    const uint8_t max_list[] = {0xf7};

    assert_header(empty, sizeof(empty), 1, 0, true);
    assert_header(cat_dog, sizeof(cat_dog), 1, 8, true);
    assert_header(max_list, sizeof(max_list), 1, 55, true);
}

void test_decode_long_string(void)
{
    const uint8_t len_56[]    = {0xb8, 0x38};
    const uint8_t len_255[]   = {0xb8, 0xff};
    const uint8_t len_1024[]  = {0xb9, 0x04, 0x00};
    const uint8_t len_64k[]   = {0xba, 0x01, 0x00, 0x00};
    const uint8_t len_16m[]   = {0xbb, 0x01, 0x00, 0x00, 0x00};
    const uint8_t len_max32[] = {0xbb, 0xff, 0xff, 0xff, 0xff};

    assert_header(len_56, sizeof(len_56), 2, 56, false);
    assert_header(len_255, sizeof(len_255), 2, 255, false);
    assert_header(len_1024, sizeof(len_1024), 3, 1024, false);
    assert_header(len_64k, sizeof(len_64k), 4, 0x10000, false);
    assert_header(len_16m, sizeof(len_16m), 5, 0x1000000, false);
    assert_header(len_max32, sizeof(len_max32), 5, 0xFFFFFFFFu, false);
}

void test_decode_long_list(void)
{
    const uint8_t len_56[]    = {0xf8, 0x38};
    const uint8_t len_256[]   = {0xf9, 0x01, 0x00};
    const uint8_t len_64k[]   = {0xfa, 0x01, 0x00, 0x00};
    const uint8_t len_max32[] = {0xfb, 0xff, 0xff, 0xff, 0xff};

    assert_header(len_56, sizeof(len_56), 2, 56, true);
    assert_header(len_256, sizeof(len_256), 3, 256, true);
    assert_header(len_64k, sizeof(len_64k), 4, 0x10000, true);
    assert_header(len_max32, sizeof(len_max32), 5, 0xFFFFFFFFu, true);
}

void test_decode_reads_header_only(void)
{
    // The buffer holds the header and nothing else: the payload is not checked.
    const uint8_t header[] = {0xb9, 0x04, 0x00};

    assert_header(header, sizeof(header), 3, 1024, false);
}

void test_decode_empty_buffer(void)
{
    const uint8_t byte[] = {0x00};
    rlp_header_t  h;

    TEST_ASSERT_FALSE(decode(byte, 0, &h));
}

void test_decode_truncated_length_bytes(void)
{
    const uint8_t str_2[]  = {0xb9, 0x04, 0x00};
    const uint8_t str_4[]  = {0xbb, 0x01, 0x00, 0x00, 0x00};
    const uint8_t list_2[] = {0xf9, 0x01, 0x00};
    const uint8_t list_4[] = {0xfb, 0x01, 0x00, 0x00, 0x00};
    rlp_header_t  h;

    TEST_ASSERT_FALSE(decode(str_2, 1, &h));
    TEST_ASSERT_FALSE(decode(str_2, 2, &h));
    TEST_ASSERT_FALSE(decode(str_4, 4, &h));
    TEST_ASSERT_FALSE(decode(list_2, 2, &h));
    TEST_ASSERT_FALSE(decode(list_4, 4, &h));
}

void test_decode_non_canonical_length(void)
{
    // A long-form length below 56 must use the short form.
    const uint8_t str_55[]  = {0xb8, 0x37};
    const uint8_t str_0[]   = {0xb8, 0x00};
    const uint8_t list_55[] = {0xf8, 0x37};
    // Leading zero byte in the length.
    const uint8_t str_lead0[]  = {0xb9, 0x00, 0x80};
    const uint8_t str_lead0b[] = {0xbb, 0x00, 0x01, 0x00, 0x00};
    const uint8_t list_lead0[] = {0xfa, 0x00, 0x01, 0x00};
    rlp_header_t  h;

    TEST_ASSERT_FALSE(decode(str_55, sizeof(str_55), &h));
    TEST_ASSERT_FALSE(decode(str_0, sizeof(str_0), &h));
    TEST_ASSERT_FALSE(decode(list_55, sizeof(list_55), &h));
    TEST_ASSERT_FALSE(decode(str_lead0, sizeof(str_lead0), &h));
    TEST_ASSERT_FALSE(decode(str_lead0b, sizeof(str_lead0b), &h));
    TEST_ASSERT_FALSE(decode(list_lead0, sizeof(list_lead0), &h));
}

void test_decode_length_over_32_bits(void)
{
    const uint8_t str_5[]  = {0xbc, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const uint8_t str_8[]  = {0xbf, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const uint8_t list_5[] = {0xfc, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const uint8_t list_8[] = {0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    rlp_header_t  h;

    TEST_ASSERT_FALSE(decode(str_5, sizeof(str_5), &h));
    TEST_ASSERT_FALSE(decode(str_8, sizeof(str_8), &h));
    TEST_ASSERT_FALSE(decode(list_5, sizeof(list_5), &h));
    TEST_ASSERT_FALSE(decode(list_8, sizeof(list_8), &h));
}

void test_decode_null_parameters(void)
{
    const uint8_t byte[] = {0x00};
    uint32_t      field_length;
    uint32_t      offset;
    bool          list;

    TEST_ASSERT_FALSE(rlp_decode_length(NULL, 1, &field_length, &offset, &list));
    TEST_ASSERT_FALSE(rlp_decode_length(byte, 1, NULL, &offset, &list));
    TEST_ASSERT_FALSE(rlp_decode_length(byte, 1, &field_length, NULL, &list));
    TEST_ASSERT_FALSE(rlp_decode_length(byte, 1, &field_length, &offset, NULL));
}

void test_can_decode_complete_headers(void)
{
    const uint8_t single[]  = {0x42};
    const uint8_t short_s[] = {0x83};
    const uint8_t short_l[] = {0xc3};
    const uint8_t long_s[]  = {0xb9, 0x04, 0x00};
    const uint8_t long_l[]  = {0xfb, 0x01, 0x00, 0x00, 0x00};
    bool          valid;

    valid = false;
    TEST_ASSERT_TRUE(rlp_can_decode(single, sizeof(single), &valid));
    TEST_ASSERT_TRUE(valid);

    valid = false;
    TEST_ASSERT_TRUE(rlp_can_decode(short_s, sizeof(short_s), &valid));
    TEST_ASSERT_TRUE(valid);

    valid = false;
    TEST_ASSERT_TRUE(rlp_can_decode(short_l, sizeof(short_l), &valid));
    TEST_ASSERT_TRUE(valid);

    valid = false;
    TEST_ASSERT_TRUE(rlp_can_decode(long_s, sizeof(long_s), &valid));
    TEST_ASSERT_TRUE(valid);

    valid = false;
    TEST_ASSERT_TRUE(rlp_can_decode(long_l, sizeof(long_l), &valid));
    TEST_ASSERT_TRUE(valid);
}

void test_can_decode_unsupported_length_size_on_first_byte(void)
{
    const uint8_t prefixes[] = {0xbc, 0xbf, 0xfc, 0xff};
    bool          valid;

    for (size_t i = 0; i < sizeof(prefixes); i++) {
        valid = true;
        TEST_ASSERT_TRUE(rlp_can_decode(&prefixes[i], 1, &valid));
        TEST_ASSERT_FALSE(valid);
    }
}

void test_can_decode_incomplete_header(void)
{
    const uint8_t long_s[] = {0xb9, 0x04, 0x00};
    const uint8_t long_l[] = {0xf9, 0x01, 0x00};
    bool          valid    = true;

    TEST_ASSERT_FALSE(rlp_can_decode(long_s, 0, &valid));
    TEST_ASSERT_FALSE(rlp_can_decode(long_s, 2, &valid));
    TEST_ASSERT_FALSE(rlp_can_decode(long_l, 2, &valid));
    // Left untouched on failure.
    TEST_ASSERT_TRUE(valid);
}

void test_can_decode_unsupported_length_size(void)
{
    const uint8_t str_5[]  = {0xbc, 0x01, 0x00, 0x00, 0x00, 0x00};
    const uint8_t list_8[] = {0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    bool          valid    = true;

    TEST_ASSERT_TRUE(rlp_can_decode(str_5, sizeof(str_5), &valid));
    TEST_ASSERT_FALSE(valid);

    valid = true;
    TEST_ASSERT_TRUE(rlp_can_decode(list_8, sizeof(list_8), &valid));
    TEST_ASSERT_FALSE(valid);

    // The length size is rejected even if the header is incomplete.
    valid = true;
    TEST_ASSERT_TRUE(rlp_can_decode(list_8, 4, &valid));
    TEST_ASSERT_FALSE(valid);
}

void test_can_decode_null_parameters(void)
{
    const uint8_t byte[] = {0x00};
    bool          valid;

    TEST_ASSERT_FALSE(rlp_can_decode(NULL, 1, &valid));
    TEST_ASSERT_FALSE(rlp_can_decode(byte, 1, NULL));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_decode_single_byte);
    RUN_TEST(test_decode_short_string);
    RUN_TEST(test_decode_short_list);
    RUN_TEST(test_decode_long_string);
    RUN_TEST(test_decode_long_list);
    RUN_TEST(test_decode_reads_header_only);
    RUN_TEST(test_decode_empty_buffer);
    RUN_TEST(test_decode_truncated_length_bytes);
    RUN_TEST(test_decode_non_canonical_length);
    RUN_TEST(test_decode_length_over_32_bits);
    RUN_TEST(test_decode_null_parameters);
    RUN_TEST(test_can_decode_complete_headers);
    RUN_TEST(test_can_decode_unsupported_length_size_on_first_byte);
    RUN_TEST(test_can_decode_incomplete_header);
    RUN_TEST(test_can_decode_unsupported_length_size);
    RUN_TEST(test_can_decode_null_parameters);
    return UNITY_END();
}
