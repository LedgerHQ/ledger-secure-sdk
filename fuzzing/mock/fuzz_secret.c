/**
 * @file fuzz_secret.c
 * @brief Shadow paths behind the secret-flow checks; see fuzz_secret.h.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "fuzz_secret.h"

#ifndef ABSOLUTION_KLEE

void fuzz_secret_fill(void *dst, size_t len, uint8_t native_byte)
{
    memset(dst, native_byte, len);
}

bool fuzz_secret_active(void)
{
    return false;
}

void fuzz_secret_check_buffer(const char *what, const void *buf, size_t len)
{
    (void) what;
    (void) buf;
    (void) len;
}

void fuzz_secret_check_string(const char *what, const char *str)
{
    (void) what;
    (void) str;
}

void fuzz_secret_end_step(void) {}

void fuzz_secret_end_input(void) {}

#else /* ABSOLUTION_KLEE */

/* KLEE intrinsics; klee/klee.h is not on the bitcode include path. */
void                           klee_make_symbolic(void *addr, size_t nbytes, const char *name);
void                           klee_assume(uintptr_t condition);
unsigned                       klee_is_symbolic(uintptr_t n);
uint32_t                       klee_get_value_i32(uint32_t expr);
uint64_t                       klee_get_value_i64(uint64_t expr);
size_t                         klee_get_obj_size(void *ptr);
__attribute__((noreturn)) void klee_report_error(const char *file,
                                                 int         line,
                                                 const char *message,
                                                 const char *suffix);
__attribute__((noreturn)) void klee_silent_exit(int status);

/* The one buffer Absolution's generated driver makes symbolic: every byte the host controls. */
extern uint8_t absolution_sym_input[] __attribute__((weak));

#define FUZZ_SECRET_KEY_LEN    64
#define FUZZ_SECRET_STRING_MAX 1024

static uint8_t fuzz_secret_key[FUZZ_SECRET_KEY_LEN];
static uint8_t fuzz_secret_native[FUZZ_SECRET_KEY_LEN];
static size_t  fuzz_secret_used;
static bool    fuzz_secret_shadow;
static bool    fuzz_secret_split;

/* True on a new copy of the path, false on the path itself. A fresh object per
 * call, so that a copy can split again. */
static bool fuzz_secret_fork(void)
{
    uint8_t side;
    klee_make_symbolic(&side, sizeof(side), "fuzz_secret_fork");
    return side != 0;
}

/* Fix every host-controlled byte to one value this path allows. Writing the
 * value back keeps later reads of the input concrete. */
static void fuzz_secret_pin_input(void)
{
    uint8_t *input = absolution_sym_input;
    size_t   size  = klee_get_obj_size(input);
    size_t   i     = 0;

    for (; i + sizeof(uint64_t) <= size; i += sizeof(uint64_t)) {
        uint64_t word;
        memcpy(&word, input + i, sizeof(word));
        const uint64_t value = klee_get_value_i64(word);
        klee_assume(word == value);
        memcpy(input + i, &value, sizeof(value));
    }
    for (; i < size; i++) {
        const uint8_t value = (uint8_t) klee_get_value_i32(input[i]);
        klee_assume(input[i] == value);
        input[i] = value;
    }
}

void fuzz_secret_fill(void *dst, size_t len, uint8_t native_byte)
{
    if (!fuzz_secret_shadow && !fuzz_secret_split && absolution_sym_input != NULL) {
        fuzz_secret_split = true;
        if (fuzz_secret_fork()) {
            fuzz_secret_shadow = true;
            fuzz_secret_pin_input();
            klee_make_symbolic(fuzz_secret_key, sizeof(fuzz_secret_key), "fuzz_secret_key");
        }
    }
    if (!fuzz_secret_shadow) {
        memset(dst, native_byte, len);
        return;
    }
    const size_t n = (len < sizeof(fuzz_secret_key)) ? len : sizeof(fuzz_secret_key);
    memcpy(dst, fuzz_secret_key, n);
    memset((uint8_t *) dst + n, native_byte, len - n);
    memset(fuzz_secret_native, native_byte, n);
    if (n > fuzz_secret_used) {
        fuzz_secret_used = n;
    }
}

bool fuzz_secret_active(void)
{
    return fuzz_secret_shadow;
}

void fuzz_secret_check_buffer(const char *what, const void *buf, size_t len)
{
    const uint8_t *bytes = buf;
    size_t         first = 0;

    if (!fuzz_secret_shadow || bytes == NULL) {
        return;
    }
    while (first < len && !klee_is_symbolic(bytes[first])) {
        first++;
    }
    if (first == len || !fuzz_secret_fork()) {
        return;
    }
    /* With the input pinned, only the key lets a byte take a second value. No
     * branch until the end, so this copy forks on a single question. */
    uint8_t  any   = 0;
    uint32_t where = (uint32_t) len;
    for (size_t i = len; i-- > first;) {
        if (klee_is_symbolic(bytes[i])) {
            const uint8_t  value   = (uint8_t) klee_get_value_i32(bytes[i]);
            const uint8_t  differs = (uint8_t) (bytes[i] != value);
            const uint32_t mask    = 0u - differs;
            where                  = ((uint32_t) i & mask) | (where & ~mask);
            any |= differs;
        }
    }
    if (any) {
        char message[160];
        snprintf(message,
                 sizeof(message),
                 "private key material reaches %s (byte %u)",
                 what,
                 (unsigned) klee_get_value_i32(where));
        klee_report_error(__FILE__, __LINE__, message, "secret.err");
    }
    klee_silent_exit(0);
}

void fuzz_secret_check_string(const char *what, const char *str)
{
    size_t len = 0;

    if (!fuzz_secret_shadow || str == NULL) {
        return;
    }
    /* Find the end from model values: branching on a key byte would constrain the key. */
    while (len < FUZZ_SECRET_STRING_MAX) {
        uint8_t c = (uint8_t) str[len];
        if (klee_is_symbolic(c)) {
            c = (uint8_t) klee_get_value_i32(c);
        }
        if (c == 0) {
            break;
        }
        len++;
    }
    /* The terminator too: a key byte the model happened to set to zero still leaks. */
    fuzz_secret_check_buffer(what, str, (len < FUZZ_SECRET_STRING_MAX) ? len + 1 : len);
}

/* A path that still allows the native key took no decision on the key. */
__attribute__((noinline)) static void fuzz_secret_check_branches(void)
{
    uint8_t moved = 0;
    for (size_t i = 0; i < fuzz_secret_used; i++) {
        moved |= fuzz_secret_key[i] ^ fuzz_secret_native[i];
    }
    klee_assume(moved == 0);
}

void fuzz_secret_end_step(void)
{
    fuzz_secret_split = false;
}

/* Not per APDU: the check pins the key, and a later APDU could no longer leak it. */
void fuzz_secret_end_input(void)
{
    if (fuzz_secret_shadow) {
        fuzz_secret_check_branches();
        klee_silent_exit(0);
    }
    fuzz_secret_split = false;
}

#endif /* ABSOLUTION_KLEE */
