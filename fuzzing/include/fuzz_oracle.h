#pragma once
/**
 * @file fuzz_oracle.h
 * @brief Signing oracles: the logic bugs no sanitizer reports.
 *
 * Memory errors and undefined behaviour crash on their own. "Signed without the
 * user's approval" or "showed one amount and signed another" run to completion,
 * so the SDK mocks report the two events these properties are about and abort on
 * a violation, like a sanitizer would:
 *
 * - every NBGL review use case calls fuzz_oracle_review() before it answers;
 * - every wrapped signing primitive calls fuzz_oracle_signature() before it signs.
 *
 * The built-in rule: a signature needs an approved review earlier in the same
 * APDU, and one approval allows fuzz_oracle_signatures_per_review() signatures.
 * Address verification and warning choices are not approvals, and a rejected
 * review withdraws any earlier approval of that APDU.
 *
 * Apps refine it through weak hooks: fuzz_oracle_unattended_signature() for
 * flows that legitimately sign without a review (swap), and
 * fuzz_oracle_check_review() / fuzz_oracle_check_signature() to compare what was
 * displayed with what gets signed.
 *
 * Opt-in rule (manifest [oracle].status_matches_sw): an APDU that shows a
 * "signed" status screen must answer 9000. Off by default, because it aborts
 * every input that reaches such a bug, so one known finding would stop each
 * libFuzzer worker early.
 *
 * The sequence harness (fuzz_sequence.c) arms the oracles for every input.
 * Library targets with their own entry keep them off unless they call
 * fuzz_oracle_begin_input().
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nbgl_use_case.h"

/** @brief One review as a mock is about to answer it. */
typedef struct {
    nbgl_operationType_t              op;       ///< As passed to the use case.
    const nbgl_contentTagValueList_t *pairs;    ///< What it displays; NULL if no list.
    bool                              approve;  ///< The answer the mock gives.
    bool                              grants;   ///< Approving it allows a signature.
} fuzz_review_t;

/** @name Harness side
 * @{ */
void fuzz_oracle_begin_input(void);  ///< Arm the oracles and forget every approval.
void fuzz_oracle_begin_step(void);   ///< Approvals do not outlive their APDU.
/** @brief The opt-in rule: fail if this APDU showed "signed" and @p sw is an error. */
void fuzz_oracle_check_status(uint16_t sw);
/** @} */

/** @name Mock side
 * @{ */
void fuzz_oracle_review(const fuzz_review_t *review);
void fuzz_oracle_signature(const uint8_t *hash, size_t hash_len);
void fuzz_oracle_review_status(nbgl_reviewStatusType_t type);
/** @} */

/** @brief Report a violated property and abort, so both engines record the input. */
void fuzz_oracle_fail(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

/** @name Reading a review (for the app hooks)
 * @{ */
size_t                        fuzz_review_count(const fuzz_review_t *review);
const nbgl_contentTagValue_t *fuzz_review_pair(const fuzz_review_t *review, size_t index);
/** @brief First pair whose tag is @p item, or NULL. */
const nbgl_contentTagValue_t *fuzz_review_find(const fuzz_review_t *review, const char *item);
/** @brief What a pair stands for: the full value behind an alias, else the value. */
const char *fuzz_review_full_value(const nbgl_contentTagValue_t *pair);
/** @} */

/** @name App hooks (weak defaults)
 * @{ */
/** @brief True while the app may sign without a review. Default: never. */
bool fuzz_oracle_unattended_signature(void);
/** @brief Signatures one approval allows. Default: 1. */
uint8_t fuzz_oracle_signatures_per_review(void);
/** @brief Called for every review, approved or not. Default: no check. */
void fuzz_oracle_check_review(const fuzz_review_t *review);
/** @brief Called for every allowed signature, before it is produced. Default: no check. */
void fuzz_oracle_check_signature(const uint8_t *hash, size_t hash_len);
/** @} */
