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

/**
 * @file gating.h
 * @brief Gating: prelude pointing to a safer signing path, displayed before a blind-signing review.
 *
 * The descriptor is received either through the SDK default APDU (CLA 0xB0) or through an
 * app-specific APDU calling gating_provide_descriptor().
 * The coin app binds the descriptor to the operation being signed with gating_bind(), then sets
 * the review prelude with gating_set_prelude(); gating_apply_warning() does both at once.
 */

#pragma once

/* Includes ------------------------------------------------------------------*/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "os_types.h"
#include "buffer.h"
#include "lcx_ecdsa.h"
#include "nbgl_use_case.h"

#if defined(HAVE_GATING)

/* Exported defines   --------------------------------------------------------*/

/**
 * Bounds of the ADDRESS field, in bytes.
 * Defaults fit raw addresses from 20 B (EVM) to 32 B (Solana public key).
 * An app may override them from its Makefile (e.g. 44 B for a base58 string).
 */
#ifndef GATING_ADDRESS_MIN_SIZE
#define GATING_ADDRESS_MIN_SIZE 20
#endif
#ifndef GATING_ADDRESS_MAX_SIZE
#define GATING_ADDRESS_MAX_SIZE 32
#endif

/** Bounds of the SELECTOR field (EVM function selector, EIP-712 schema hash, ...). */
#define GATING_SELECTOR_MIN_SIZE 1
#define GATING_SELECTOR_MAX_SIZE 32

/** Size of the DOMAIN_HASH and PRIMARY_TYPE_HASH fields (structured message). */
#define GATING_HASH_SIZE 32

#define GATING_INTRO_MSG_MAX_SIZE 100
#define GATING_TINY_URL_MAX_SIZE  30

/** Worst-case TLV overhead (tag + length) for one field. */
#define GATING_TLV_FIELD_OVERHEAD 4
#define GATING_TAG_COUNT          11

/** Largest descriptor payload accepted by the chunk reassembly. */
#define GATING_MAX_PAYLOAD_SIZE                                                      \
    ((GATING_TAG_COUNT * GATING_TLV_FIELD_OVERHEAD) + 1 /* type */ + 1 /* version */ \
     + GATING_ADDRESS_MAX_SIZE + sizeof(uint64_t) + GATING_SELECTOR_MAX_SIZE         \
     + (2 * GATING_HASH_SIZE) + GATING_INTRO_MSG_MAX_SIZE + GATING_TINY_URL_MAX_SIZE \
     + 1 /* tx type */                                                               \
     + CX_ECDSA_SHA256_SIG_MAX_ASN1_LENGTH)

/** The prelude is displayed once every GATING_DISPLAY_PERIOD gated signing operations. */
#define GATING_DISPLAY_PERIOD 10

/* Exported enumerations -----------------------------------------------------*/
typedef enum {
    GATING_TX_TYPE_TRANSACTION = 0x00,
    GATING_TX_TYPE_MESSAGE     = 0x01,  ///< Structured message (e.g. EIP-712 typed data)
    GATING_TX_TYPE_COUNT,
} gating_tx_type_t;

/** Result of a descriptor reception, mapped to status words by gating_status_to_sw(). */
typedef enum {
    GATING_SUCCESS,             ///< Descriptor stored
    GATING_NOT_ALLOWED,         ///< Descriptor bound to the review in progress, or app busy
    GATING_INVALID_SIGNATURE,   ///< Descriptor signature rejected
    GATING_INVALID_DESCRIPTOR,  ///< Descriptor malformed or rejected by the app
} gating_status_t;

/* Exported types, structures, unions ----------------------------------------*/

/** Verified Gating descriptor. */
typedef struct {
    uint64_t         chain_id;
    uint8_t          address[GATING_ADDRESS_MAX_SIZE];
    uint8_t          selector[GATING_SELECTOR_MAX_SIZE];
    uint8_t          domain_hash[GATING_HASH_SIZE];
    uint8_t          primary_type_hash[GATING_HASH_SIZE];
    char             intro_msg[GATING_INTRO_MSG_MAX_SIZE + 1];
    char             tiny_url[GATING_TINY_URL_MAX_SIZE + 1];
    uint8_t          address_len;   ///< 0 when the ADDRESS tag was not received
    uint8_t          selector_len;  ///< 0 when the SELECTOR tag was not received
    bool             chain_id_received;
    bool             domain_hash_received;
    bool             primary_type_hash_received;
    gating_tx_type_t tx_type;
} gating_descriptor_t;

/** Operation being signed, to which the stored descriptor must be bound. */
typedef struct {
    gating_tx_type_t type;
    /** Coin-app data forwarded untouched to handle_check_gating_transaction() */
    const void *app_data;
} gating_context_t;

/* Exported functions prototypes--------------------------------------------- */

#if defined(HAVE_GATING_APDU)
/**
 * @brief Handle the SDK default APDU (CLA 0xB0, INS DEFAULT_APDU_INS_GATING).
 *
 * P1 0x01: descriptor, chunked as described in apdu_chunks.h.
 *
 * @param[in] buffer     APDU data
 * @param[in] buffer_len APDU data length
 * @param[in] p1         APDU P1
 * @param[in] p2         APDU P2
 * @return Status word
 */
bolos_err_t gating_handle_apdu(const uint8_t *buffer, size_t buffer_len, uint8_t p1, uint8_t p2);
#endif  // HAVE_GATING_APDU

/**
 * @brief Parse, verify and store a Gating descriptor.
 *
 * The descriptor replaces the stored one, unless that one is bound to the operation in progress
 * (between gating_bind() and gating_clear()).
 *
 * @param[in] payload Complete TLV descriptor
 * @return GATING_SUCCESS, GATING_NOT_ALLOWED, GATING_INVALID_SIGNATURE or
 *         GATING_INVALID_DESCRIPTOR
 */
gating_status_t gating_provide_descriptor(const buffer_t *payload);

/**
 * @brief Standard status word of a Gating status.
 *
 * @param[in] status Status returned by gating_provide_descriptor()
 * @return Status word of status_words.h
 */
uint16_t gating_status_to_sw(gating_status_t status);

/**
 * @brief Bind the stored descriptor to the operation being signed.
 *
 * To be called once the operation is known, before its blind-signing review. Does nothing when
 * no descriptor is stored. A bound descriptor is kept until gating_clear(): until then, a new
 * descriptor is refused and any further bind fails.
 *
 * Gating is optional: an operation without descriptor is not gated and the result is true. An app
 * that requires a descriptor must check gating_is_received() itself.
 *
 * @param[in] ctx Operation being signed
 * @return false if the stored descriptor does not match the operation or is already bound
 */
bool gating_bind(const gating_context_t *ctx);

/**
 * @brief Flag a blind-signing review as gated signing and set its prelude.
 *
 * Sets GATED_SIGNING_WARN and clears @c warning->prelude. The prelude is then set from the
 * descriptor bound by gating_bind(), once every GATING_DISPLAY_PERIOD approved signatures.
 * Only one warning can hold the Gating prelude at a time. This call detaches it from the
 * previous warning. If a prelude is set, @p warning must remain valid and writable until
 * gating_clear() or the next call to gating_set_prelude().
 *
 * @param[in,out] warning Review warning, other fields are kept
 */
void gating_set_prelude(nbgl_warning_t *warning);

/**
 * @brief Bind the stored descriptor to the operation being signed and set the prelude.
 *
 * Calls gating_bind() then, on success, gating_set_prelude(). Without a stored descriptor, the
 * result is true, as for gating_bind(). The same warning lifetime requirements apply.
 *
 * @param[in,out] warning Review warning, other fields are kept
 * @param[in]     ctx     Operation being signed
 * @return false if the stored descriptor does not match the operation or is already bound
 */
bool gating_apply_warning(nbgl_warning_t *warning, const gating_context_t *ctx);

/**
 * @brief Persist the display counter of the operation bound by gating_bind().
 *
 * To be called once the user approved the signature, before gating_clear().
 */
void gating_on_approval(void);

/**
 * @brief Detach the Gating prelude from its warning and drop the stored descriptor.
 *
 * To be called on every end of the review, approved, rejected or aborted on error, and never
 * while it is displayed. The app does not need to reset @c warning->prelude.
 */
void gating_clear(void);

/**
 * @brief Tell whether a descriptor is stored.
 */
bool gating_is_received(void);

#endif  // HAVE_GATING
