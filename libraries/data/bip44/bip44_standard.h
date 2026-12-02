/*****************************************************************************
 *   (c) 2026 Ledger SAS.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *****************************************************************************/

#pragma once

#include <stdbool.h>  // bool
#include <stddef.h>   // size_t
#include <stdint.h>   // uint*_t

#include "bip32_path_pattern.h"

/**
 * @file bip44_standard.h
 * @brief Standard wallet paths of the BIP44 family.
 *
 * BIP44 describes the paths of a hierarchical wallet as m / purpose' / coin_type' / account' /
 * change / address_index. BIP49, BIP84, BIP86 and the others reuse that layout with another
 * purpose. This module tells whether a path is one of these standard paths, so that an application
 * can, for instance, export a key without asking the user, and ask only for the others.
 *
 * It is built on bip32_path_match(): a path is standard if, for one of the purposes and one of the
 * coin types, its first levels are hardened, the account is at most the allowed maximum, and any
 * further level is not hardened. The purpose 48 (BIP48 multisig) has one more hardened level, the
 * script type, which must be 1' or 2'.
 */

/** Largest account a wallet is recommended to use. */
#define BIP44_MAX_ACCOUNT_RECOMMENDED 100u

/** Largest address index a wallet is recommended to use. Not checked by bip44_is_standard(). */
#define BIP44_MAX_ADDRESS_INDEX_RECOMMENDED 50000u

/** What makes a path standard for an application. */
typedef struct {
    /** Accepted purposes, without the hardened bit. NULL for the default ones: 44, 49, 84, 86, 87,
     * 45 and 48. */
    const uint32_t *purposes;
    size_t          purposes_count;
    /** Accepted coin types, without the hardened bit. */
    const uint32_t *coin_types;
    size_t          coin_types_count;
    /** Largest accepted account, without the hardened bit, included. */
    uint32_t max_account;
    /** Other paths that are also standard, for instance the ones of a specific wallet. */
    const bip32_path_pattern_t *extra;
    size_t                      extra_count;
} bip44_standard_t;

/**
 * Tell whether a path is a standard path.
 *
 * @param[in] path
 *   Indexes of the path, the hardened bit included.
 * @param[in] path_len
 *   Number of indexes.
 * @param[in] rules
 *   What makes a path standard.
 *
 * @return true if the path is standard, false otherwise.
 */
bool bip44_is_standard(const uint32_t *path, size_t path_len, const bip44_standard_t *rules);
