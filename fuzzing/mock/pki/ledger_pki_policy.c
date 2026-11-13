/*
 * PKI certificate gate, under fuzzer control.
 *
 * The real check_signature_with_pki() (lib_pki/ledger_pki.c) verifies a
 * certificate before an app accepts a descriptor. In a fuzz build the syscall
 * mocks return defaults, so it always fails with MISSING_CERTIFICATE and
 * everything behind the gate is unreachable. This overrides it.
 *
 * Returning success is memory-safe: the gate is pure validation and neither
 * copies nor arithmetically combines the fuzzer's bytes, so nothing downstream
 * sees data it would not otherwise see.
 *
 * The verdict comes from the input's environment (fuzz_env.pki_fail, see
 * fuzz_env.h), so the rejection branch is reachable too. Zero accepts, like
 * every other environment field.
 */

#include <stdint.h>

#include "ledger_pki.h"
#include "buffer.h"
#include "ox_ec.h"
#include "fuzz_env.h"

check_signature_with_pki_status_t __wrap_check_signature_with_pki(const buffer_t hash,
                                                                  const uint8_t *expected_key_usage,
                                                                  const cx_curve_t *expected_curve,
                                                                  const buffer_t    signature)
{
    (void) hash;
    (void) expected_key_usage;
    (void) expected_curve;
    (void) signature;

    if (fuzz_env.pki_fail != 0) {
        return CHECK_SIGNATURE_WITH_PKI_MISSING_CERTIFICATE;
    }
    return CHECK_SIGNATURE_WITH_PKI_SUCCESS;
}
