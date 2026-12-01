#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>

#include "unity.h"
#include "Mockos_io_seph_cmd.h"

#include "os_print.h"
#include "os_helpers.h"
#include "os_utils.h"

static char   output_buffer[1024];
static size_t output_pos = 0;

static void capture_printf(const char *data, uint16_t len, int num_calls)
{
    (void) num_calls;
    if (output_pos + len < sizeof(output_buffer)) {
        memcpy(output_buffer + output_pos, data, len);
        output_pos += len;
        output_buffer[output_pos] = '\0';
    }
}

void setUp(void)
{
    Mockos_io_seph_cmd_Init();
    os_io_seph_cmd_printf_StubWithCallback(capture_printf);
    memset(output_buffer, 0, sizeof(output_buffer));
    output_pos = 0;
}

void tearDown(void)
{
    Mockos_io_seph_cmd_Verify();
    Mockos_io_seph_cmd_Destroy();
}

// ****************************************************************************
// Unit Tests for mcu_usb_printf (PRINTF)
// ****************************************************************************

// Test printf with %llu
void test_printf_llu(void)
{
    uint64_t value = 9876543210123456789ULL;

    mcu_usb_printf("(DEC) unsigned_value: %llu", value);
    TEST_ASSERT_EQUAL_STRING("(DEC) unsigned_value: 9876543210123456789", output_buffer);
}

// Test printf with %lld
void test_printf_lld(void)
{
    int64_t value = -123456789012345LL;

    mcu_usb_printf("(DEC) signed_value: %lld", value);
    TEST_ASSERT_EQUAL_STRING("(DEC) signed_value: -123456789012345", output_buffer);
}

// Test printf with %llx
void test_printf_llx(void)
{
    uint64_t value = 0x123456789ABCDEF0ULL;

    mcu_usb_printf("(HEX) value: 0x%llx", value);
    TEST_ASSERT_EQUAL_STRING("(HEX) value: 0x123456789abcdef0", output_buffer);
}

// Test printf with %llX with padding
void test_printf_llX_padded(void)
{
    uint64_t value = 0x123456789ABCDEF0ULL;

    mcu_usb_printf("(HEX) value: 0x%020llX", value);
    TEST_ASSERT_EQUAL_STRING("(HEX) value: 0x0000123456789ABCDEF0", output_buffer);
}

// Test printf with %d with padding
void test_printf_d_padded(void)
{
    int32_t value = 4662;

    mcu_usb_printf("Padding: '%25d'", value);
    TEST_ASSERT_EQUAL_STRING("Padding: '                     4662'", output_buffer);
}

// Test printf with long padding
void test_printf_long_padding(void)
{
    int64_t value = 4661ULL;

    mcu_usb_printf("Padding: '%67lld'", value);
    TEST_ASSERT_EQUAL_STRING(
        "Padding: '                                                               4661'",
        output_buffer);
}

// Test printf with short padding
void test_printf_short_padding(void)
{
    int64_t value = 123454661ULL;

    mcu_usb_printf("Padding: '%5lld'", value);
    TEST_ASSERT_EQUAL_STRING("Padding: '123454661'", output_buffer);
}

// ****************************************************************************
// Unit Tests for snprintf
// ****************************************************************************

// Test snprintf with %lld
void test_snprintf_lld(void)
{
    int64_t value      = -123456789012345LL;
    char    expected[] = "Dec: -123456789012345";
    int     written;

    // use cast because on x86 platform, type can be different (in default standard headers)
    written = snprintf(output_buffer, sizeof(output_buffer), "Dec: %lld", (long long) value);
    TEST_ASSERT_EQUAL_STRING(expected, output_buffer);
    TEST_ASSERT_EQUAL_INT(strlen(expected), written);
}

// Test snprintf with %llX with padding
void test_snprintf_llX_padded(void)
{
    uint64_t value      = 0x123456789ABCDEF0ULL;
    char     expected[] = "Hex: 0x123456789ABCDEF0";
    int      written;

    // use cast because on x86 platform, type can be different (in default standard headers)
    written = snprintf(
        output_buffer, sizeof(output_buffer), "Hex: 0x%016llX", (unsigned long long) value);
    TEST_ASSERT_EQUAL_STRING(expected, output_buffer);
    TEST_ASSERT_EQUAL_INT(strlen(expected), written);
}

// Test snprintf with small buffer
void test_snprintf_small_buffer(void)
{
    char buf[1];
    int  written;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
    written = snprintf(buf, 1, "Hello");
#pragma GCC diagnostic pop
    TEST_ASSERT_EQUAL_STRING("", buf);  // Buffer should only contain '\0'
    // snprintf should return the number of bytes that would have been written
    // "Hello" = 5 bytes (excluding '\0')
    TEST_ASSERT_EQUAL_INT(5, written);
}

// ****************************************************************************
// Unit Tests for snprintf basic format specifiers
// ****************************************************************************

// The SDK specifiers (%.*H, %.*h, %.*s taking an unsigned long) are not known by the compiler.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#pragma GCC diagnostic ignored "-Wformat-zero-length"
#pragma GCC diagnostic ignored "-Wformat-truncation"

void test_snprintf_empty_format(void)
{
    char buf[8] = "xxxxxxx";

    TEST_ASSERT_EQUAL_INT(0, snprintf(buf, sizeof(buf), ""));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_snprintf_string_and_char(void)
{
    int written = snprintf(output_buffer, sizeof(output_buffer), "[%s|%c|%%]", "abc", 'Z');

    TEST_ASSERT_EQUAL_STRING("[abc|Z|%]", output_buffer);
    TEST_ASSERT_EQUAL_INT(9, written);
}

void test_snprintf_string_with_length(void)
{
    size_t len = 3;

    snprintf(output_buffer, sizeof(output_buffer), "<%.*s>", len, "abcdef");
    TEST_ASSERT_EQUAL_STRING("<abc>", output_buffer);
}

void test_snprintf_signed_decimal(void)
{
    snprintf(output_buffer, sizeof(output_buffer), "%d|%d|%5d|%05d", 0, 4662, 42, 42);
    TEST_ASSERT_EQUAL_STRING("0|4662|   42|00042", output_buffer);
}

void test_snprintf_negative_decimal(void)
{
    snprintf(
        output_buffer, sizeof(output_buffer), "%d|%d|%6d|%06d", -42, (int) 0x80000000, -42, -42);
    TEST_ASSERT_EQUAL_STRING("-42|-2147483648|   -42|-00042", output_buffer);
}

void test_snprintf_unsigned_decimal(void)
{
    snprintf(output_buffer, sizeof(output_buffer), "%u|%u|%u", 0u, 4662u, 4294967295u);
    TEST_ASSERT_EQUAL_STRING("0|4662|4294967295", output_buffer);
}

void test_snprintf_hex(void)
{
    snprintf(
        output_buffer, sizeof(output_buffer), "%x|%X|%08x|%02X", 0xBEEFu, 0xBEEFu, 0x1Fu, 0x5u);
    TEST_ASSERT_EQUAL_STRING("beef|BEEF|0000001f|05", output_buffer);
}

void test_snprintf_pointer(void)
{
    snprintf(output_buffer, sizeof(output_buffer), "%p", (void *) (uintptr_t) 0x1234);
    TEST_ASSERT_EQUAL_STRING("1234", output_buffer);
}

void test_snprintf_hex_dump(void)
{
    const uint8_t data[] = {0x00, 0x0F, 0xA5, 0xFF};
    size_t        len    = sizeof(data);

    snprintf(output_buffer, sizeof(output_buffer), "%.*H|%.*h", len, data, len, data);
    TEST_ASSERT_EQUAL_STRING("000FA5FF|000fa5ff", output_buffer);

    snprintf(output_buffer, sizeof(output_buffer), "[%.*H]", (size_t) 0, data);
    TEST_ASSERT_EQUAL_STRING("[]", output_buffer);
}

void test_snprintf_exact_fit_and_truncation(void)
{
    char buf[6 + 1];
    int  written;

    // The buffer holds exactly the string and its terminator.
    written = snprintf(buf, 5 + 1, "%s", "Hello");
    TEST_ASSERT_EQUAL_STRING("Hello", buf);
    TEST_ASSERT_EQUAL_INT(5, written);

    // One byte short: truncated, but the length that would have been written is returned.
    written = snprintf(buf, 4 + 1, "%s", "Hello");
    TEST_ASSERT_EQUAL_STRING("Hell", buf);
    TEST_ASSERT_EQUAL_INT(5, written);

    // Truncation inside a number conversion.
    written = snprintf(buf, 3 + 1, "%u", 123456u);
    TEST_ASSERT_EQUAL_STRING("123", buf);
    TEST_ASSERT_EQUAL_INT(6, written);
}

void test_snprintf_bad_params(void)
{
    char buf[8] = "xxxxxxx";

    TEST_ASSERT_EQUAL_INT(-1, snprintf(NULL, 8, "abc"));
    TEST_ASSERT_EQUAL_INT(-1, snprintf(buf, 0, "abc"));
    // Unknown conversion.
    TEST_ASSERT_EQUAL_INT(-1, snprintf(buf, sizeof(buf), "%q", 1));
}

#pragma GCC diagnostic pop

// ****************************************************************************
// Unit Tests for snprintf with UTF-8 strings
// ****************************************************************************

// Test snprintf with small buffer
void test_snprintf_utf8_small_buffer(void)
{
    // Used to check snprintf didn't wrote any byte after the expected limit
    char canary_mark[] = "Canary";
    char buf[2 + 1 + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    // Write the Canary
    strcpy(&buf[2 + 1], canary_mark);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
    written = snprintf(buf, 2 + 1, "été");  // 0xC3 0xA9 0x74 0xC3 0xA9 0x00
#pragma GCC diagnostic pop
    TEST_ASSERT_EQUAL_STRING("é", buf);                  // Buffer should only contain 'é'
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[2 + 1]);  // Check if Canary is still 'alive'
    // snprintf should return the number of bytes that would have been written
    // "été" = 5 bytes (excluding '\0')
    TEST_ASSERT_EQUAL_INT(5, written);

    // Same, but with only 1 byte => the UTF-8 character 'é' will be lost
    // Write the Canary
    strcpy(&buf[1 + 1], canary_mark);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
    written = snprintf(buf, 1 + 1, "été");  // 0xC3 0xA9 0x74 0xC3 0xA9 0x00
#pragma GCC diagnostic pop
    // Improved snprintf, who doesn't cut a utf-8 character
    TEST_ASSERT_EQUAL_INT(0,
                          (uint8_t) buf[0]);  // The invalid 0xC3 character was replaced by a '\0'
    TEST_ASSERT_EQUAL_INT(0x00, buf[1]);      // '\0'
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[1 + 1]);  // Check if Canary is still 'alive'
    // snprintf should return the number of bytes that would have been written
    // "été" = 5 bytes (excluding '\0')
    TEST_ASSERT_EQUAL_INT(5, written);
}

// Check an UTF-8 string ending with a multi-bytes character using 2 bytes
void test_snprintf_utf8_strings_2(void)
{
    char canary_mark[]
        = "Canary";  // Used to check snprintf didn't wrote any byte after the expected limit
    char string[] = "toto_àé";  // toto_à + 0xC3 0xA9

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 2, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 2 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 2 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 2, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 3 bytes => the last 2+2 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 3, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'
}

// Check an UTF-8 string ending with a multi-bytes character using 3 bytes
void test_snprintf_utf8_strings_3(void)
{
    char canary_mark[]
        = "Canary";  // Used to check snprintf didn't wrote any byte after the expected limit
    char string[] = "toto_àด";  // toto_à + 0xE0 0xB8 0x94

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 3, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 2, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // fourth pass: write the full string minus 3 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 3, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 4 bytes => the last 2+3 bytes will be removed
    strcpy(&buf[len + 1 - 4], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 4, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 4]);  // Check if Canary is still 'alive'
}

// Check an UTF-8 string ending with a multi-bytes character using 4 bytes
void test_snprintf_utf8_strings_4(void)
{
    char canary_mark[]
        = "Canary";  // Used to check snprintf didn't wrote any byte after the expected limit
    char string[] = "toto_à𐊶";  // toto_à + 0xF0 0x90 0x8A 0xB6

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 4, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 1, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 2, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // fourth pass: write the full string minus 3 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 3, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'

    // Fifth pass: write the full string minus 4 bytes => the last 4 bytes will be removed
    strcpy(&buf[len + 1 - 4], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 4, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 4]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 5 bytes => the last 2+4 bytes will be removed
    strcpy(&buf[len + 1 - 5], canary_mark);  // Write the Canary at the right location
    written = snprintf(buf, len + 1 - 5, "%s", string);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 5]);  // Check if Canary is still 'alive'
}

// ****************************************************************************
// Unit Tests for strlcpy with UTF-8 strings (based on the snprintf ones)
// ****************************************************************************

void test_strlcpy_utf8_bad_params(void)
{
    char   buf[10];
    char   string[] = "toto_é";        // toto_ + 0xC3 0xA9 + '\0'
    size_t len      = strlen(string);  // strlen returns the number of bytes without the ending '\0'

    // src = NULL => strlcpy must return 0
    TEST_ASSERT_EQUAL_INT(0, strlcpy_utf8(buf, NULL, sizeof(buf)));

    // dstlen = 0 => strlcpy must return strlen(string)
    TEST_ASSERT_EQUAL_INT(len, strlcpy_utf8(buf, string, 0));

    // dst = NULL => strlcpy must return strlen(string)
    TEST_ASSERT_EQUAL_INT(len, strlcpy_utf8(NULL, string, sizeof(buf)));

    // make string wrong by removing one of the ending two UTF-8 bytes
    // despite non truncation occurred as strlen(string)+1 < sizeof(buf), buf will contain a valid
    // string
    string[len - 1] = '\0';  // toto_ + 0xC3 + '\0'
    TEST_ASSERT_EQUAL_INT(strlen(string), strlcpy_utf8(buf, string, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("toto_", buf);  // Check the right string was copied
}

// Check an UTF-8 string ending with a multi-bytes character using 2 bytes
void test_strlcpy_utf8_strings_2(void)
{
    char canary_mark[]
        = "Canary";  // Used to check strlcpy didn't wrote any byte after the expected limit
    char string[] = "toto_àé";  // toto_à + 0xC3 0xA9

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 2, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 2 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 2 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 2);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 3 bytes => the last 2+2 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 3);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'
}

// Check an UTF-8 string ending with a multi-bytes character using 3 bytes
void test_strlcpy_utf8_strings_3(void)
{
    char canary_mark[]
        = "Canary";  // Used to check strlcpy didn't wrote any byte after the expected limit
    char string[] = "toto_àด";  // toto_à + 0xE0 0xB8 0x94

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 3, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 2);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // fourth pass: write the full string minus 3 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 3);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 4 bytes => the last 2+3 bytes will be removed
    strcpy(&buf[len + 1 - 4], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 4);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 4]);  // Check if Canary is still 'alive'
}

// Check an UTF-8 string ending with a multi-bytes character using 4 bytes
void test_strlcpy_utf8_strings_4(void)
{
    char canary_mark[]
        = "Canary";  // Used to check strlcpy didn't wrote any byte after the expected limit
    char string[] = "toto_à𐊶";  // toto_à + 0xF0 0x90 0x8A 0xB6

    char buf[sizeof(string) + sizeof(canary_mark)];  // sizeof take in account the '\0'
    int  written;

    size_t len = strlen(string);  // strlen returns the number of bytes without the ending '\0'
    TEST_ASSERT_EQUAL_INT(5 + 2 + 4, len);
    TEST_ASSERT_EQUAL_INT(sizeof(string), len + 1);

    // First pass: write the full string
    strcpy(&buf[len + 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING(string, buf);                 // Check the full string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1]);  // Check if Canary is still 'alive'

    // Second pass: write the full string minus 1 byte => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 1], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 1);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 1]);  // Check if Canary is still 'alive'

    // Third pass: write the full string minus 2 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 2], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 2);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 2]);  // Check if Canary is still 'alive'

    // fourth pass: write the full string minus 3 bytes => the last 3 bytes will be removed
    strcpy(&buf[len + 1 - 3], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 3);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 3]);  // Check if Canary is still 'alive'

    // Fifth pass: write the full string minus 4 bytes => the last 4 bytes will be removed
    strcpy(&buf[len + 1 - 4], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 4);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_à", buf);                   // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 4]);  // Check if Canary is still 'alive'

    // Last pass: write the full string minus 5 bytes => the last 2+4 bytes will be removed
    strcpy(&buf[len + 1 - 5], canary_mark);  // Write the Canary at the right location
    written = strlcpy_utf8(buf, string, len + 1 - 5);
    TEST_ASSERT_EQUAL_INT(len, written);

    TEST_ASSERT_EQUAL_STRING("toto_", buf);                    // Check the right string was copied
    TEST_ASSERT_EQUAL_STRING(canary_mark, &buf[len + 1 - 5]);  // Check if Canary is still 'alive'
}

// ****************************************************************************
// Main Unit Tests
// ****************************************************************************

int main(void)
{
    UNITY_BEGIN();
    // PRINTF tests
    RUN_TEST(test_printf_llu);
    RUN_TEST(test_printf_lld);
    RUN_TEST(test_printf_llx);
    RUN_TEST(test_printf_llX_padded);
    RUN_TEST(test_printf_long_padding);
    RUN_TEST(test_printf_short_padding);
    RUN_TEST(test_printf_d_padded);
    // snprintf tests
    RUN_TEST(test_snprintf_lld);
    RUN_TEST(test_snprintf_llX_padded);
    RUN_TEST(test_snprintf_small_buffer);
    // snprintf basic format specifiers
    RUN_TEST(test_snprintf_empty_format);
    RUN_TEST(test_snprintf_string_and_char);
    RUN_TEST(test_snprintf_string_with_length);
    RUN_TEST(test_snprintf_signed_decimal);
    RUN_TEST(test_snprintf_negative_decimal);
    RUN_TEST(test_snprintf_unsigned_decimal);
    RUN_TEST(test_snprintf_hex);
    RUN_TEST(test_snprintf_pointer);
    RUN_TEST(test_snprintf_hex_dump);
    RUN_TEST(test_snprintf_exact_fit_and_truncation);
    RUN_TEST(test_snprintf_bad_params);
    // snprintf utf-8 tests
    RUN_TEST(test_snprintf_utf8_small_buffer);
    RUN_TEST(test_snprintf_utf8_strings_2);
    RUN_TEST(test_snprintf_utf8_strings_3);
    RUN_TEST(test_snprintf_utf8_strings_4);
    // strlcpy utf-8 tests
    RUN_TEST(test_strlcpy_utf8_bad_params);
    RUN_TEST(test_strlcpy_utf8_strings_2);
    RUN_TEST(test_strlcpy_utf8_strings_3);
    RUN_TEST(test_strlcpy_utf8_strings_4);
    return UNITY_END();
}
