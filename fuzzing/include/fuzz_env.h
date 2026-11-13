#pragma once
/**
 * @file fuzz_env.h
 * @brief The per-input environment: what the user and the device answer.
 *
 * A real session depends on more than the APDUs: the user approves or rejects,
 * a certificate may be missing, the secure element may refuse a key, and the
 * app's settings change which paths exist at all. The sequence harness reads
 * these from the first @ref FUZZ_ENV_LEN bytes of every input, so the fuzzer and
 * KLEE drive them like any other input instead of Absolution having to sample a
 * mock's private global.
 *
 * | byte | meaning                                                         |
 * | ---- | --------------------------------------------------------------- |
 * | 0    | bit 0: UI rejects (NBGL choice callbacks get @c false)          |
 * | 1    | bit 0: crypto fails, bit 1: PKI check fails,                    |
 * |      | bit 2: only signing fails (key derivation still succeeds)       |
 * | 2..3 | settings bits, little endian, mapped by fuzz_settings_apply()   |
 *
 * Signing alone failing is the case to reach in an app that derives a key
 * before its review (to show an address) and signs after it: with every
 * crypto call failing, the derivation fails first and the review never opens.
 *
 * Zero is always the happy path, so an all-zero environment means "user
 * approves, device cooperates, default settings".
 */

#include <stdbool.h>
#include <stdint.h>

#define FUZZ_ENV_LEN 4

/** @name fuzz_env_t::crypto_fail bits
 * @{ */
#define FUZZ_CRYPTO_FAIL_ALL  0x01  ///< Wrapped key derivation and signing fail.
#define FUZZ_CRYPTO_FAIL_SIGN 0x02  ///< Wrapped signing fails, derivation succeeds.
/** @} */

typedef struct {
    uint8_t  ui_reject;    ///< NBGL choice callbacks receive @c false.
    uint8_t  crypto_fail;  ///< FUZZ_CRYPTO_FAIL_* bits.
    uint8_t  pki_fail;     ///< Wrapped check_signature_with_pki() fails.
    uint16_t settings;     ///< App-defined bits; names come from the manifest [env].
} fuzz_env_t;

/** @brief The environment of the input being run; read by the SDK mocks. */
extern fuzz_env_t fuzz_env;

/** @brief Decode @ref FUZZ_ENV_LEN raw bytes into @p env. */
void fuzz_env_load(fuzz_env_t *env, const uint8_t raw[FUZZ_ENV_LEN]);

/**
 * @brief Wrapped key derivation mocks call this to decide whether to fail.
 *
 * True under FUZZ_CRYPTO_FAIL_ALL, and records that a failure was injected. An
 * app that then stops on LEDGER_ASSERT fails closed on a secure-element error,
 * which os_sched_exit() does not report as a crash.
 */
bool fuzz_env_crypto_fails(void);

/** @brief Same, for wrapped signing mocks: true under either crypto_fail bit. */
bool fuzz_env_sign_fails(void);

/** @brief Non-zero once a crypto mock failed on purpose during the current APDU. */
extern uint8_t fuzz_env_crypto_failed;

/**
 * @brief App hook: map @c env->settings onto the app's settings storage.
 *
 * Called once per input, after fuzz_app_reset(). The weak default does nothing.
 */
void fuzz_settings_apply(const fuzz_env_t *env);
