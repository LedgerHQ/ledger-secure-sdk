/**
 * @file fuzz_env.c
 * @brief Storage for the per-input environment, and the step trace.
 *
 * In the shared mock library because the mocks read @ref fuzz_env in every
 * target. Library targets that never call fuzz_env_load() keep it at zero (the
 * happy path), or let Absolution sample it from the prefix.
 */

#include <stdio.h>
#include <stdlib.h>

#include "fuzz_sequence.h"

fuzz_env_t fuzz_env;
uint8_t    fuzz_env_crypto_failed;

void fuzz_env_load(fuzz_env_t *env, const uint8_t raw[FUZZ_ENV_LEN])
{
    env->ui_reject   = raw[0] & 0x01;
    env->crypto_fail = ((raw[1] & 0x01) ? FUZZ_CRYPTO_FAIL_ALL : 0)
                       | ((raw[1] & 0x04) ? FUZZ_CRYPTO_FAIL_SIGN : 0);
    env->pki_fail          = (raw[1] >> 1) & 0x01;
    env->settings          = (uint16_t) (raw[2] | (raw[3] << 8));
    fuzz_env_crypto_failed = 0;
}

static bool fuzz_env_fails(uint8_t bits)
{
    if (fuzz_env.crypto_fail & bits) {
        fuzz_env_crypto_failed = 1;
        return true;
    }
    return false;
}

bool fuzz_env_crypto_fails(void)
{
    return fuzz_env_fails(FUZZ_CRYPTO_FAIL_ALL);
}

bool fuzz_env_sign_fails(void)
{
    return fuzz_env_fails(FUZZ_CRYPTO_FAIL_ALL | FUZZ_CRYPTO_FAIL_SIGN);
}

__attribute__((weak)) void fuzz_settings_apply(const fuzz_env_t *env)
{
    (void) env;
}

/*
 * One line per step on stderr when FUZZ_TRACE is set. scripts/selftest.py
 * replays seeds with it to check every seed is accepted. Lives here rather than
 * in fuzz_sequence.c because a target's own sources are built with the stdio
 * renames of ledger_harness_harden_fuzz_target().
 */
void fuzz_trace_step(const fuzz_step_t *step, uint16_t sw)
{
    static int enabled = -1;
    if (enabled < 0) {
        enabled = getenv("FUZZ_TRACE") != NULL;
    }
    if (!enabled) {
        return;
    }
    if (step->index == FUZZ_SETUP_STEP) {
        fprintf(stderr, "[fuzz] step=setup");
    }
    else {
        fprintf(stderr, "[fuzz] step=%u", step->index);
    }
    fprintf(stderr,
            " cmd=%s apdu=%02x%02x%02x%02x len=%zu",
            step->spec ? step->spec->name : (step->index == FUZZ_SETUP_STEP ? "setup" : "raw"),
            step->apdu_len > 0 ? step->apdu[0] : 0,
            step->apdu_len > 1 ? step->apdu[1] : 0,
            step->apdu_len > 2 ? step->apdu[2] : 0,
            step->apdu_len > 3 ? step->apdu[3] : 0,
            step->apdu_len);
    if (step->parsed) {
        fprintf(stderr, " sw=%04x\n", sw);
    }
    else {
        fprintf(stderr, " sw=unparsed\n");
    }
}
