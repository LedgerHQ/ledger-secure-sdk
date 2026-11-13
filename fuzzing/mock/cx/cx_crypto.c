/* Crypto and personalization mocks.
 * fuzz_env.crypto_fail (see fuzz_env.h) toggles selected success and failure paths.
 *
 * The four signing/keygen entry points are reached through -Wl,--wrap (see
 * ledger_harness_harden_fuzz_target), hence the __wrap_ prefixes: a wrap is explicit and
 * order-independent, where a second definition would depend on link order.
 *
 * Private keys go through fuzz_secret_fill() (see fuzz_secret.h); public keys and
 * signatures stay constants, so they never depend on the key.
 */

#include <string.h>
#include <stdint.h>

#include "cx.h"
#include "os.h"
#include "fuzz_env.h"
#include "fuzz_oracle.h"
#include "fuzz_secret.h"

bolos_err_t os_perso_get_master_key_identifier(uint8_t *identifier, size_t identifier_length)
{
    if (identifier != NULL && identifier_length != 0) {
        memset(identifier, 0, identifier_length);
    }
    return 0;
}

void os_perso_derive_node_with_seed_key(unsigned int        mode __attribute__((unused)),
                                        cx_curve_t          curve __attribute__((unused)),
                                        const unsigned int *path __attribute__((unused)),
                                        unsigned int        path_len __attribute__((unused)),
                                        unsigned char      *privateKey,
                                        unsigned char      *chain,
                                        unsigned char      *seed_key __attribute__((unused)),
                                        unsigned int        seed_key_length __attribute__((unused)))
{
    if (privateKey != NULL) {
        fuzz_secret_fill(privateKey, 64, 0x42);
    }
    if (chain != NULL) {
        memset(chain, 0, 32);
    }
}

void os_perso_derive_node_bip32(cx_curve_t          curve __attribute__((unused)),
                                const unsigned int *path __attribute__((unused)),
                                unsigned int        path_len __attribute__((unused)),
                                unsigned char      *privateKey,
                                unsigned char      *chain)
{
    if (privateKey != NULL) {
        fuzz_secret_fill(privateKey, 64, 0x42);
    }
    if (chain != NULL) {
        memset(chain, 0, 32);
    }
}

void os_perso_derive_eip2333(cx_curve_t          curve __attribute__((unused)),
                             const unsigned int *path __attribute__((unused)),
                             unsigned int        pathLength __attribute__((unused)),
                             unsigned char      *privateKey)
{
    if (privateKey != NULL) {
        fuzz_secret_fill(privateKey, 32, 0x42);
    }
}

cx_err_t cx_ecdomain_parameters_length(cx_curve_t cv __attribute__((unused)), size_t *length)
{
    if (length == NULL) {
        return CX_INVALID_PARAMETER;
    }
    *length = 32;
    return CX_OK;
}

/*
 * Curve order in bits.
 *
 * Without this, the only definition is the auto-generated weak stub, which
 * returns CX_OK and never writes *length -- so cx_ecdsa_verify_no_throw() reads
 * an uninitialised domain_bit_length and shifts by it (lib_cxng/src/cx_ecdsa.c,
 * via initialize_hash). CX_CHECK sees success, so the only symptom is
 * nondeterministic behaviour, which for a fuzzer means irreproducible coverage.
 *
 */
cx_err_t cx_ecdomain_size(cx_curve_t cv __attribute__((unused)), size_t *length)
{
    if (length == NULL) {
        return CX_INVALID_PARAMETER;
    }
    *length = 256;
    return CX_OK;
}

cx_err_t __wrap_bip32_derive_with_seed_init_privkey_256(unsigned int derivation_mode
                                                        __attribute__((unused)),
                                                        cx_curve_t curve __attribute__((unused)),
                                                        const uint32_t *path
                                                        __attribute__((unused)),
                                                        size_t path_len __attribute__((unused)),
                                                        cx_ecfp_256_private_key_t *privkey,
                                                        uint8_t                   *chain_code,
                                                        unsigned char *seed __attribute__((unused)),
                                                        size_t seed_len __attribute__((unused)))
{
    if (fuzz_env_crypto_fails()) {
        return CX_INTERNAL_ERROR;
    }
    if (privkey != NULL) {
        memset(privkey, 0, sizeof(*privkey));
        privkey->curve = CX_CURVE_256K1;
        privkey->d_len = 32;
        fuzz_secret_fill(privkey->d, 32, 0x01);
    }
    if (chain_code != NULL) {
        memset(chain_code, 0, 32);
    }
    return CX_OK;
}

cx_err_t __wrap_cx_ecfp_generate_pair_no_throw(cx_curve_t             curve __attribute__((unused)),
                                               cx_ecfp_public_key_t  *pubkey,
                                               cx_ecfp_private_key_t *privkey
                                               __attribute__((unused)),
                                               bool keepprivate __attribute__((unused)))
{
    if (pubkey != NULL) {
        memset(pubkey, 0, sizeof(*pubkey));
        pubkey->curve = CX_CURVE_256K1;
        pubkey->W_len = 65;
        pubkey->W[0]  = 0x04;
        memset(&pubkey->W[1], 0xAA, 32);
        memset(&pubkey->W[33], 0xBB, 32);
    }
    return CX_OK;
}

cx_err_t cx_ecpoint_export(const cx_ecpoint_t *p __attribute__((unused)),
                           uint8_t            *x,
                           size_t              x_len,
                           uint8_t            *y,
                           size_t              y_len)
{
    if (x != NULL) {
        memset(x, 0xAA, x_len);
    }
    if (y != NULL) {
        memset(y, 0xBB, y_len);
    }
    return CX_OK;
}

cx_err_t __wrap_cx_ecdsa_sign_no_throw(const cx_ecfp_private_key_t *key __attribute__((unused)),
                                       uint32_t                     mode __attribute__((unused)),
                                       cx_md_t                      hashID __attribute__((unused)),
                                       const uint8_t               *hash,
                                       size_t                       hash_len,
                                       uint8_t                     *sig,
                                       size_t                      *sig_len,
                                       uint32_t                    *info)
{
    fuzz_oracle_signature(hash, hash_len);
    if (fuzz_env_sign_fails()) {
        return CX_INTERNAL_ERROR;
    }
    static const uint8_t dummy_der[]
        = {0x30, 0x44, 0x02, 0x20, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
           0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
           0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x20, 0x02, 0x02, 0x02, 0x02,
           0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
           0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02};

    if (sig != NULL && sig_len != NULL) {
        size_t copy = sizeof(dummy_der);
        if (copy > *sig_len) {
            copy = *sig_len;
        }
        memcpy(sig, dummy_der, copy);
        *sig_len = copy;
    }
    if (info != NULL) {
        *info = CX_ECCINFO_PARITY_ODD;
    }
    return CX_OK;
}

cx_err_t __wrap_cx_ecschnorr_sign_no_throw(const cx_ecfp_private_key_t *key __attribute__((unused)),
                                           uint32_t       mode __attribute__((unused)),
                                           cx_md_t        hashID __attribute__((unused)),
                                           const uint8_t *msg,
                                           size_t         msg_len,
                                           uint8_t       *sig,
                                           size_t        *sig_len)
{
    fuzz_oracle_signature(msg, msg_len);
    if (fuzz_env_sign_fails()) {
        return CX_INTERNAL_ERROR;
    }
    if (sig != NULL && sig_len != NULL && *sig_len >= 64) {
        memset(sig, 0x42, 64);
        *sig_len = 64;
    }
    return CX_OK;
}

cx_err_t cx_get_random_bytes(void *buffer, size_t len)
{
    if (buffer != NULL && len > 0) {
        memset(buffer, 0x42, len);
    }
    return CX_OK;
}
