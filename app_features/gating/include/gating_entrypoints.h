/*******************************************************************************
 *   (c) 2026 Ledger SAS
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
 ********************************************************************************/
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "gating.h"

/*
The handle functions must be defined by each Coin application implementing the Gating feature.

These functions are called by the common Gating code to check the chain-specific content of the
descriptor, and to persist the display counter.
*/

#ifdef HAVE_GATING

/**
 * @brief Tell whether a descriptor may be received in the current app state.
 *
 * @return true to accept the descriptor, false to answer SWO_COMMAND_NOT_ALLOWED
 */
bool handle_gating_reception_allowed(void);

/**
 * @brief Validate the chain-specific fields of a received descriptor.
 *
 * Called after TLV parsing and signature verification, before the descriptor is stored.
 * The app checks which optional fields it requires for the given tx_type (ADDRESS, or
 * DOMAIN_HASH and PRIMARY_TYPE_HASH), their format and size. Return false to reject the
 * descriptor.
 *
 * The SDK accepts a descriptor without ADDRESS: the app must reject it when the operation type
 * requires one, otherwise the descriptor would match any address.
 *
 * @param[in] descriptor Verified descriptor
 * @return true if the descriptor is acceptable
 */
bool handle_check_gating_descriptor(const gating_descriptor_t *descriptor);

/**
 * @brief Check the stored descriptor against the operation under review.
 *
 * Called by gating_bind() once the descriptor type matches the operation type. Return
 * false when the descriptor does not apply to the operation (chain, address, selector): the
 * review must then be refused.
 *
 * @param[in] descriptor Stored descriptor
 * @param[in] app_data   Coin-app data of the gating_context_t given to gating_bind()
 * @return true if the descriptor matches the operation
 */
bool handle_check_gating_transaction(const gating_descriptor_t *descriptor, const void *app_data);

/**
 * @brief Read the persistent display counter.
 */
uint8_t handle_gating_get_counter(void);

/**
 * @brief Write the persistent display counter.
 */
void handle_gating_set_counter(uint8_t counter);

#endif  // HAVE_GATING
