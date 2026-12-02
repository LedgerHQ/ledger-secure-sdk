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

#include "os_utils.h"

/**
 * @file bip32_path_pattern.h
 * @brief Matching of BIP32 derivation paths against a table of patterns.
 *
 * A path is a sequence of 32-bit indexes, the most significant bit marking a hardened one. A
 * pattern describes the accepted shape of a path, level by level: whether the index is hardened
 * and which values it may take. The application provides the table; the library only tells which
 * pattern, if any, a path matches. What to do with the answer (accept, ask the user, refuse) is up
 * to the application.
 *
 * @code{.c}
 * // m/44'/0'/account'/change/index, with at most 100 accounts and a change of 0 or 1.
 * static const bip32_level_t legacy[] = {
 *     BIP32_LEVEL_HARDENED(44),
 *     BIP32_LEVEL_HARDENED(0),
 *     BIP32_LEVEL_HARDENED_UP_TO(100),
 *     BIP32_LEVEL_UNHARDENED_UP_TO(1),
 *     BIP32_LEVEL_UNHARDENED_UP_TO(50000),
 * };
 * static const bip32_path_pattern_t patterns[] = {
 *     BIP32_PATTERN(PATH_LEGACY, legacy, 0),
 * };
 *
 * if (bip32_path_match(path, path_len, patterns, ARRAYLEN(patterns)) == PATH_LEGACY) { ... }
 * @endcode
 */

/** Returned by bip32_path_match() when no pattern matches. */
#define BIP32_PATH_NO_MATCH (-1)

/** Number of extra unhardened steps allowed after the listed levels, without limit. */
#define BIP32_PATH_ANY_EXTRA SIZE_MAX

/** Whether the index of a level must be hardened. */
typedef enum {
    BIP32_HARDENED_NO,      ///< The index must not be hardened.
    BIP32_HARDENED_YES,     ///< The index must be hardened.
    BIP32_HARDENED_EITHER,  ///< The index may or may not be hardened.
} bip32_hardening_t;

/** Constraint on one level of a path. */
typedef struct {
    bip32_hardening_t hardening;
    uint32_t          min;  ///< Smallest accepted index, hardened bit excluded.
    uint32_t          max;  ///< Largest accepted index, hardened bit excluded.
} bip32_level_t;

/** A level made of this hardened index only. */
#define BIP32_LEVEL_HARDENED(index)          \
    {                                        \
        BIP32_HARDENED_YES, (index), (index) \
    }

/** A level made of this unhardened index only. */
#define BIP32_LEVEL_UNHARDENED(index)       \
    {                                       \
        BIP32_HARDENED_NO, (index), (index) \
    }

/** A hardened level whose index is at most @p max. */
#define BIP32_LEVEL_HARDENED_UP_TO(max) \
    {                                   \
        BIP32_HARDENED_YES, 0, (max)    \
    }

/** An unhardened level whose index is at most @p max. */
#define BIP32_LEVEL_UNHARDENED_UP_TO(max) \
    {                                     \
        BIP32_HARDENED_NO, 0, (max)       \
    }

/** A hardened level whose index is between @p min and @p max, both included. */
#define BIP32_LEVEL_HARDENED_RANGE(min, max) \
    {                                        \
        BIP32_HARDENED_YES, (min), (max)     \
    }

/** An unhardened level whose index is between @p min and @p max, both included. */
#define BIP32_LEVEL_UNHARDENED_RANGE(min, max) \
    {                                          \
        BIP32_HARDENED_NO, (min), (max)        \
    }

/** A level of any index, hardened or not, at most @p max. */
#define BIP32_LEVEL_ANY_UP_TO(max)      \
    {                                   \
        BIP32_HARDENED_EITHER, 0, (max) \
    }

/** A level of any index, hardened or not. */
#define BIP32_LEVEL_ANY                       \
    {                                         \
        BIP32_HARDENED_EITHER, 0, 0x7FFFFFFFu \
    }

/** Accepted shape of a path. */
typedef struct {
    int                  id;                    ///< Value returned on a match, not negative.
    const bip32_level_t *levels;                ///< Constraints on the first levels.
    size_t               levels_count;          ///< Number of constraints.
    size_t               max_extra_unhardened;  ///< Unhardened steps allowed after the levels.
} bip32_path_pattern_t;

/**
 * Define a pattern from an array of levels.
 *
 * @param[in] id
 *   Value returned when the pattern matches, not negative.
 * @param[in] levels
 *   Array of bip32_level_t, not a pointer: its size is taken from the declaration.
 * @param[in] max_extra_unhardened
 *   Number of unhardened steps allowed after the levels: 0 for exactly the listed levels,
 *   BIP32_PATH_ANY_EXTRA for any number.
 */
#define BIP32_PATTERN(id, levels, max_extra_unhardened)          \
    {                                                            \
        (id), (levels), ARRAYLEN(levels), (max_extra_unhardened) \
    }

/**
 * Tell whether a path matches a list of levels, with the rules of bip32_path_matches_pattern().
 * The levels are read as they are, so they can be built at run time.
 *
 * @param[in] path
 *   Indexes of the path.
 * @param[in] path_len
 *   Number of indexes.
 * @param[in] levels
 *   Constraints on the first levels.
 * @param[in] levels_count
 *   Number of constraints.
 * @param[in] max_extra_unhardened
 *   Unhardened steps allowed after the levels.
 *
 * @return true if the path matches.
 */
bool bip32_path_matches_levels(const uint32_t      *path,
                               size_t               path_len,
                               const bip32_level_t *levels,
                               size_t               levels_count,
                               size_t               max_extra_unhardened);

/**
 * Tell whether a path matches a pattern.
 *
 * @param[in] path
 *   Indexes of the path.
 * @param[in] path_len
 *   Number of indexes.
 * @param[in] pattern
 *   Pattern to match.
 *
 * @return true if the path has at least as many indexes as the pattern has levels, each of the
 * first ones satisfies its level, and any further one is unhardened and within the allowed
 * number of extra steps.
 */
bool bip32_path_matches_pattern(const uint32_t             *path,
                                size_t                      path_len,
                                const bip32_path_pattern_t *pattern);

/**
 * Find the first pattern a path matches.
 *
 * @param[in] path
 *   Indexes of the path.
 * @param[in] path_len
 *   Number of indexes.
 * @param[in] patterns
 *   Table of patterns, tried in order.
 * @param[in] patterns_count
 *   Number of patterns.
 *
 * @return the id of the first matching pattern, BIP32_PATH_NO_MATCH if there is none.
 */
int bip32_path_match(const uint32_t             *path,
                     size_t                      path_len,
                     const bip32_path_pattern_t *patterns,
                     size_t                      patterns_count);
