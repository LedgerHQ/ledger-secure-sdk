/**
 * @file fuzz_oracle.c
 * @brief Approval bookkeeping behind the signing oracles; see fuzz_oracle.h.
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz_oracle.h"
#include "status_words.h"

static bool    fuzz_oracle_armed;
static uint8_t fuzz_oracle_grants;
static bool    fuzz_oracle_signed_shown;

void fuzz_oracle_begin_input(void)
{
    fuzz_oracle_armed        = true;
    fuzz_oracle_grants       = 0;
    fuzz_oracle_signed_shown = false;
}

void fuzz_oracle_begin_step(void)
{
    fuzz_oracle_grants       = 0;
    fuzz_oracle_signed_shown = false;
}

void fuzz_oracle_review_status(nbgl_reviewStatusType_t type)
{
    switch (type) {
        case STATUS_TYPE_TRANSACTION_SIGNED:
        case STATUS_TYPE_MESSAGE_SIGNED:
        case STATUS_TYPE_OPERATION_SIGNED:
            fuzz_oracle_signed_shown = true;
            break;
        default:
            break;
    }
}

void fuzz_oracle_check_status(uint16_t sw)
{
    if (!fuzz_oracle_armed || !fuzz_oracle_signed_shown) {
        return;
    }
    /* No response at all is a different bug (the host hangs), not a wrong answer. */
    if (sw != SWO_SUCCESS && sw != SWO_NO_RESPONSE) {
        fuzz_oracle_fail("the device showed a \"signed\" status but the APDU answered SW %04X", sw);
    }
}

void fuzz_oracle_fail(const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "==fuzz== ORACLE: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr,
            "\n==fuzz== The app ran to completion but broke a signing property; this is the "
            "finding.\n");
    fflush(stderr);
    abort();
}

void fuzz_oracle_review(const fuzz_review_t *review)
{
    if (!fuzz_oracle_armed) {
        return;
    }
    fuzz_oracle_check_review(review);
    if (review->grants) {
        fuzz_oracle_grants = review->approve ? fuzz_oracle_signatures_per_review() : 0;
    }
}

void fuzz_oracle_signature(const uint8_t *hash, size_t hash_len)
{
    if (!fuzz_oracle_armed) {
        return;
    }
    if (!fuzz_oracle_unattended_signature()) {
        if (fuzz_oracle_grants == 0) {
            fuzz_oracle_fail("signature requested without an approved review in this APDU");
        }
        fuzz_oracle_grants--;
    }
    fuzz_oracle_check_signature(hash, hash_len);
}

size_t fuzz_review_count(const fuzz_review_t *review)
{
    return (review->pairs != NULL) ? review->pairs->nbPairs : 0;
}

const nbgl_contentTagValue_t *fuzz_review_pair(const fuzz_review_t *review, size_t index)
{
    const nbgl_contentTagValueList_t *list = review->pairs;
    if (list == NULL || index >= list->nbPairs) {
        return NULL;
    }
    if (list->pairs != NULL) {
        return &list->pairs[index];
    }
    if (list->callback != NULL) {
        return list->callback((uint8_t) (list->startIndex + index));
    }
    return NULL;
}

const nbgl_contentTagValue_t *fuzz_review_find(const fuzz_review_t *review, const char *item)
{
    for (size_t i = 0; i < fuzz_review_count(review); i++) {
        const nbgl_contentTagValue_t *pair = fuzz_review_pair(review, i);
        if (pair != NULL && pair->item != NULL && strcmp(pair->item, item) == 0) {
            return pair;
        }
    }
    return NULL;
}

const char *fuzz_review_full_value(const nbgl_contentTagValue_t *pair)
{
    if (pair->aliasValue && pair->extension != NULL && pair->extension->fullValue != NULL) {
        return pair->extension->fullValue;
    }
    return pair->value;
}

__attribute__((weak)) bool fuzz_oracle_unattended_signature(void)
{
    return false;
}

__attribute__((weak)) uint8_t fuzz_oracle_signatures_per_review(void)
{
    return 1;
}

__attribute__((weak)) void fuzz_oracle_check_review(const fuzz_review_t *review)
{
    (void) review;
}

__attribute__((weak)) void fuzz_oracle_check_signature(const uint8_t *hash, size_t hash_len)
{
    (void) hash;
    (void) hash_len;
}
