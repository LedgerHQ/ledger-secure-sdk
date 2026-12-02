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

#include "bip32.h"
#include "bip32_path_pattern.h"
#include "os_pic.h"

static bool level_matches(uint32_t index, const bip32_level_t *level)
{
    bool     hardened = (index & BIP32_HARDENED_MASK) != 0;
    uint32_t value    = index & ~BIP32_HARDENED_MASK;

    if ((level->hardening == BIP32_HARDENED_YES) && !hardened) {
        return false;
    }
    if ((level->hardening == BIP32_HARDENED_NO) && hardened) {
        return false;
    }
    return (value >= level->min) && (value <= level->max);
}

bool bip32_path_matches_levels(const uint32_t      *path,
                               size_t               path_len,
                               const bip32_level_t *levels,
                               size_t               levels_count,
                               size_t               max_extra_unhardened)
{
    if (((path == NULL) && (path_len > 0)) || ((levels == NULL) && (levels_count > 0))) {
        return false;
    }
    if (path_len < levels_count) {
        return false;
    }
    // Written as a difference so that "any number of extra steps" cannot overflow.
    if ((path_len - levels_count) > max_extra_unhardened) {
        return false;
    }

    for (size_t i = 0; i < levels_count; i++) {
        if (!level_matches(path[i], &levels[i])) {
            return false;
        }
    }
    for (size_t i = levels_count; i < path_len; i++) {
        if ((path[i] & BIP32_HARDENED_MASK) != 0) {
            return false;
        }
    }
    return true;
}

bool bip32_path_matches_pattern(const uint32_t             *path,
                                size_t                      path_len,
                                const bip32_path_pattern_t *pattern)
{
    if (pattern == NULL) {
        return false;
    }
    // The levels of a static pattern are linked in ROM.
    const bip32_level_t *levels = (pattern->levels != NULL) ? PIC(pattern->levels) : NULL;

    return bip32_path_matches_levels(
        path, path_len, levels, pattern->levels_count, pattern->max_extra_unhardened);
}

int bip32_path_match(const uint32_t             *path,
                     size_t                      path_len,
                     const bip32_path_pattern_t *patterns,
                     size_t                      patterns_count)
{
    if ((patterns == NULL) && (patterns_count > 0)) {
        return BIP32_PATH_NO_MATCH;
    }
    for (size_t i = 0; i < patterns_count; i++) {
        if (bip32_path_matches_pattern(path, path_len, &patterns[i])) {
            return patterns[i].id;
        }
    }
    return BIP32_PATH_NO_MATCH;
}
