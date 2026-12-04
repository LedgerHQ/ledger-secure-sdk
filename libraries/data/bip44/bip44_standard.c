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

#include <stddef.h>  // NULL

#include "bip44_standard.h"
#include "os_pic.h"
#include "os_utils.h"

/* Purpose of BIP48, which has a hardened script type after the account. */
#define PURPOSE_MULTISIG_SCRIPT 48

static const uint32_t default_purposes[] = {44, 49, 84, 86, 87, 45, PURPOSE_MULTISIG_SCRIPT};

static bool matches_purpose(const uint32_t *path,
                            size_t          path_len,
                            uint32_t        purpose,
                            uint32_t        coin_type,
                            uint32_t        max_account)
{
    const bip32_level_t levels[] = {
        BIP32_LEVEL_HARDENED(purpose),
        BIP32_LEVEL_HARDENED(coin_type),
        BIP32_LEVEL_HARDENED_UP_TO(max_account),
        BIP32_LEVEL_HARDENED_RANGE(1, 2),
    };
    size_t levels_count = (purpose == PURPOSE_MULTISIG_SCRIPT) ? 4 : 3;

    return bip32_path_matches_levels(path, path_len, levels, levels_count, BIP32_PATH_ANY_EXTRA);
}

bool bip44_is_standard(const uint32_t *path, size_t path_len, const bip44_standard_t *rules)
{
    const uint32_t *purposes       = default_purposes;
    size_t          purposes_count = ARRAYLEN(default_purposes);

    if (rules == NULL) {
        return false;
    }
    // The tables of a static configuration are linked in ROM.
    if (rules->purposes != NULL) {
        purposes       = PIC(rules->purposes);
        purposes_count = rules->purposes_count;
    }

    if (rules->coin_types != NULL) {
        const uint32_t *coin_types = PIC(rules->coin_types);

        for (size_t p = 0; p < purposes_count; p++) {
            for (size_t c = 0; c < rules->coin_types_count; c++) {
                if (matches_purpose(
                        path, path_len, purposes[p], coin_types[c], rules->max_account)) {
                    return true;
                }
            }
        }
    }

    const bip32_path_pattern_t *extra = (rules->extra != NULL) ? PIC(rules->extra) : NULL;

    return bip32_path_match(path, path_len, extra, rules->extra_count) != BIP32_PATH_NO_MATCH;
}
