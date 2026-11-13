# SDK functions every harness target routes to a mock. The fuzzer links them
# with -Wl,--wrap; the symbolic build renames the mocks' __wrap_X to X instead.
#   os_explicit_zero_BSS_segment  zeroing BSS would erase the state Absolution
#                                 just restored (fuzzing/mock/fuzz_runtime.c).
#   explicit_bzero                MSan cannot see through it, so every
#                                 SDK-zeroed buffer reads as uninitialised.
#   check_signature_with_pki      the real gate always fails (certificate
#                                 syscalls are stubbed); verdict from
#                                 fuzz_env.pki_fail (fuzzing/mock/pki/ledger_pki_policy.c).
#   bip32_derive_..., cx_*_no_throw  real keygen/signing rejects every mocked
#                                 value early; verdict from fuzz_env.crypto_fail
#                                 (fuzzing/mock/cx/cx_crypto.c).
set(LEDGER_FUZZ_WRAPS
    os_explicit_zero_BSS_segment
    explicit_bzero
    check_signature_with_pki
    bip32_derive_with_seed_init_privkey_256
    cx_ecfp_generate_pair_no_throw
    cx_ecdsa_sign_no_throw
    cx_ecschnorr_sign_no_throw)

# lib_alloc on host malloc (fuzzing/mock/alloc/host_mem_alloc.c): <target>_hostmem
# and every symbolic target, where pointer arithmetic over a symbolic pool
# stalls the solver.
set(LEDGER_FUZZ_HOSTMEM_WRAPS mem_init mem_alloc mem_realloc mem_free)
