#pragma once
/**
 * @file fuzz_secret.h
 * @brief Secret-flow checks (KLEE only): private key material must not reach
 *        the host or the screen, and the app must not branch on it.
 *
 * Every mock that hands key material to the app writes it with
 * fuzz_secret_fill(). Natively that writes the fixed byte the mocks always
 * used and the checks do nothing: a fuzzer sees values, not where they came
 * from.
 *
 * Under KLEE the path keeps that fixed key, so exploration does not change.
 * The first fill of an APDU also splits off a shadow path. The shadow fixes
 * every host-controlled byte (the symbolic input) to one value the path
 * allows and makes the key symbolic instead, so in the shadow a value that
 * can still change depends on the key:
 *
 * - fuzz_secret_check_buffer() / fuzz_secret_check_string(): a key-dependent
 *   byte in something the host or the user sees is a leak, reported as
 *   testN.secret.err "private key material reaches <sink> (byte N)";
 * - fuzz_secret_end_input(): if the path no longer allows the key the mocks
 *   use natively, a branch or a memory index depended on the key. KLEE
 *   reports it as testN.user.err "invalid klee_assume call (provably false)"
 *   with fuzz_secret_check_branches() on the stack.
 *
 * The shadow runs to the end of the input, so a key one APDU keeps and a later
 * one sends or branches on is still caught, and it writes a test only for a
 * finding. Mocked crypto returns constants, so a public key or a signature
 * never depends on the key: what does was computed from the raw key bytes by
 * the app.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Write @p len bytes of key material; @p native_byte is what every byte holds natively. */
void fuzz_secret_fill(void *dst, size_t len, uint8_t native_byte);

/** @brief True on a shadow path, where the checks run. Natively always false. */
bool fuzz_secret_active(void);

/** @brief Report key-dependent bytes in @p buf, which the host or the user sees as @p what. */
void fuzz_secret_check_buffer(const char *what, const void *buf, size_t len);

/** @brief fuzz_secret_check_buffer() for a C string, its NUL included; NULL is ignored. */
void fuzz_secret_check_string(const char *what, const char *str);

/** @brief The APDU is over: the next APDU's first fill splits a new shadow. A shadow carries on. */
void fuzz_secret_end_step(void);

/** @brief The input is over: check the shadow for key-dependent branches and end it. */
void fuzz_secret_end_input(void);
