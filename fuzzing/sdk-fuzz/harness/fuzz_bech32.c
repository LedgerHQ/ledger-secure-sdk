/* Absolution dispatcher for Bech32/Bech32m and SegWit addresses (decode/encode/canonical form). */

#include "mocks.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "segwit_addr.h"

#include "fuzz_harness.h"

const fuzz_command_spec_t fuzz_commands[] = {
    {.cla = 0x00, .ins = 0x01},
    {.cla = 0x00, .ins = 0x02},
    {.cla = 0x00, .ins = 0x03},
    {.cla = 0x00, .ins = 0x04},
};
FUZZ_COMMAND_COUNT();

/* The API takes no buffer sizes: callers must provide the sizes documented in segwit_addr.h.
 * Exact-size heap buffers let the sanitizer report any access past them. */
static void *alloc_exact(size_t size)
{
    void *p = malloc(size > 0 ? size : 1);
    FUZZ_CHECK(p != NULL);
    return p;
}

/* Null-terminated heap copy of `size` bytes. */
static char *copy_string(const uint8_t *data, size_t size)
{
    char *s = alloc_exact(size + 1);
    if (size > 0) {
        memcpy(s, data, size);
    }
    s[size] = '\0';
    return s;
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char) (c - 'A' + 'a') : c;
}

/* Whether `a` equals `b` once lowercased. */
static bool equal_ignore_case(const char *a, const char *b)
{
    size_t i = 0;

    for (; a[i] != '\0' && b[i] != '\0'; i++) {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return a[i] == b[i];
}

/* A string that decodes is re-encoded to the same string, in lowercase. */
static void check_bech32_decode(const uint8_t *data, size_t size)
{
    char    *input      = copy_string(data, size);
    size_t   len        = strlen(input);
    char    *hrp        = alloc_exact(len >= 7 ? len - 6 : 1);
    uint8_t *values     = alloc_exact(len >= 8 ? len - 8 : 1);
    size_t   values_len = 0;

    bech32_encoding enc = bech32_decode(hrp, values, &values_len, input);

    if (enc != BECH32_ENCODING_NONE) {
        FUZZ_CHECK(enc == BECH32_ENCODING_BECH32 || enc == BECH32_ENCODING_BECH32M);
        FUZZ_CHECK(strlen(hrp) + 7 + values_len == len);
        for (size_t i = 0; i < values_len; i++) {
            FUZZ_CHECK(values[i] < 32);
        }

        char *again = alloc_exact(strlen(hrp) + values_len + 8);
        FUZZ_CHECK(bech32_encode(again, hrp, values, values_len, enc) == 1);
        FUZZ_CHECK(equal_ignore_case(again, input));
        free(again);
    }

    free(values);
    free(hrp);
    free(input);
}

/* What encodes decodes back to the same human readable part, values and encoding. */
static void check_bech32_encode(const uint8_t *data, size_t size)
{
    if (size < 2) {
        return;
    }
    bech32_encoding enc        = (bech32_encoding) (data[0] % 3);
    size_t          hrp_len    = data[1] % (size - 1);
    char           *hrp        = copy_string(data + 2, hrp_len > size - 2 ? size - 2 : hrp_len);
    const uint8_t  *values     = data + 2 + strlen(hrp);
    size_t          values_len = size - 2 - strlen(hrp);

    char *out = alloc_exact(strlen(hrp) + values_len + 8);
    if (bech32_encode(out, hrp, values, values_len, enc) == 1) {
        FUZZ_CHECK(enc == BECH32_ENCODING_BECH32 || enc == BECH32_ENCODING_BECH32M);
        FUZZ_CHECK(strlen(out) == strlen(hrp) + 7 + values_len);

        size_t   len     = strlen(out);
        char    *hrp_out = alloc_exact(len >= 7 ? len - 6 : 1);
        uint8_t *dec     = alloc_exact(len >= 8 ? len - 8 : 1);
        size_t   dec_len = 0;

        FUZZ_CHECK(bech32_decode(hrp_out, dec, &dec_len, out) == enc);
        FUZZ_CHECK(strcmp(hrp_out, hrp) == 0);
        FUZZ_CHECK(dec_len == values_len);
        FUZZ_CHECK(values_len == 0 || memcmp(dec, values, values_len) == 0);

        free(dec);
        free(hrp_out);
    }

    free(out);
    free(hrp);
}

/* An address that decodes is re-encoded to the same address, in lowercase. */
static void check_segwit_decode(const uint8_t *data, size_t size, const char *hrp)
{
    char    *addr     = copy_string(data, size);
    uint8_t *prog     = alloc_exact(40);
    size_t   prog_len = 0;
    int      ver      = -1;

    if (segwit_addr_decode(&ver, prog, &prog_len, hrp, addr) == 1) {
        FUZZ_CHECK(ver >= 0 && ver <= 16);
        FUZZ_CHECK(prog_len >= 2 && prog_len <= 40);
        FUZZ_CHECK(ver != 0 || prog_len == 20 || prog_len == 32);

        char *again = alloc_exact(73 + strlen(hrp));
        FUZZ_CHECK(segwit_addr_encode(again, hrp, ver, prog, prog_len) == 1);
        FUZZ_CHECK(equal_ignore_case(again, addr));
        free(again);
    }

    free(prog);
    free(addr);
}

/* What encodes as an address decodes back to the same version and program. */
static void check_segwit_encode(const uint8_t *data, size_t size, const char *hrp)
{
    if (size < 1) {
        return;
    }
    int            ver      = (int8_t) data[0];
    const uint8_t *prog     = data + 1;
    size_t         prog_len = size - 1;

    uint8_t *prog_copy = alloc_exact(prog_len);
    if (prog_len > 0) {
        memcpy(prog_copy, prog, prog_len);
    }

    char *out = alloc_exact(73 + strlen(hrp));
    if (segwit_addr_encode(out, hrp, ver, prog_copy, prog_len) == 1) {
        uint8_t *dec     = alloc_exact(40);
        size_t   dec_len = 0;
        int      dec_ver = -1;

        FUZZ_CHECK(segwit_addr_decode(&dec_ver, dec, &dec_len, hrp, out) == 1);
        FUZZ_CHECK(dec_ver == ver);
        FUZZ_CHECK(dec_len == prog_len);
        FUZZ_CHECK(memcmp(dec, prog_copy, prog_len) == 0);
        free(dec);
    }

    free(out);
    free(prog_copy);
}

void fuzz_app_dispatch(void *cmd)
{
    (void) cmd;
    if (!fuzz_tail_ptr || fuzz_tail_len < 2) {
        return;
    }

    uint8_t        mode        = fuzz_tail_ptr[0] % 4;
    const char    *hrp         = (fuzz_tail_ptr[1] & 1) ? "tb" : "bc";
    const uint8_t *payload     = fuzz_tail_ptr + 2;
    size_t         payload_len = fuzz_tail_len - 2;

    switch (mode) {
        case 0:
            check_bech32_decode(payload, payload_len);
            break;
        case 1:
            check_bech32_encode(payload, payload_len);
            break;
        case 2:
            check_segwit_decode(payload, payload_len, hrp);
            break;
        case 3:
            check_segwit_encode(payload, payload_len, hrp);
            break;
    }
}
