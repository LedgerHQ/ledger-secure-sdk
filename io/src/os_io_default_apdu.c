/*****************************************************************************
 *   (c) 2025 Ledger SAS.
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

/* Includes ------------------------------------------------------------------*/
#include <string.h>
#include <stdint.h>
#include "exceptions.h"
#include "lcx_hash.h"
#include "lcx_sha512.h"
#include "os_utils.h"
#include "os_apdu.h"
#include "os_debug.h"
#include "os_pin.h"
#include "os_id.h"
#include "os_seed.h"
#include "os_app.h"
#include "os_pki.h"
#include "os_registry.h"
#include "os_io_default_apdu.h"
#include "status_words.h"
#if defined(HAVE_SEED_COOKIE)
// TODO: Remove seed cookie APDU handling
#include "perso_private_syscalls.h"
#endif  // HAVE_SEED_COOKIE
#if defined(HAVE_ADDRESS_BOOK)
#include "address_book.h"
#endif
#if defined(HAVE_TX_CHECK)
#include "transaction_check.h"
#endif
#if defined(HAVE_GATING)
#include "gating.h"
#endif
#if defined(NBGL_USE_CASE) && !defined(HAVE_BOLOS)
// Info & Settings of the app displayed on request (the only way without Home, NBGL_NO_HOME)
#define HAVE_DEFAULT_APDU_INFO_AND_SETTINGS
#include "nbgl_use_case.h"
#endif  // NBGL_USE_CASE && !HAVE_BOLOS

/* Private enumerations ------------------------------------------------------*/

/* Private types, structures, unions -----------------------------------------*/

/* Private defines------------------------------------------------------------*/
#define OS_STACK_INIT_VALUE 0xFF

/* Private macros-------------------------------------------------------------*/

/* Private functions prototypes ----------------------------------------------*/

/* Exported variables --------------------------------------------------------*/
extern void _stack;
extern void _estack;

/* Private variables ---------------------------------------------------------*/

/* Private functions ---------------------------------------------------------*/
static bolos_err_t get_version(uint8_t *buffer_out, size_t *buffer_out_length)
{
    bolos_err_t err                   = SWO_CONDITIONS_NOT_SATISFIED;
    size_t      max_buffer_out_length = *buffer_out_length;
    int         str_length            = 0;

    *buffer_out_length = 0;

#if defined(HAVE_BOLOS)
    if (max_buffer_out_length >= (strlen("BOLOS") + strlen(VERSION) + 3 + 2)) {
        buffer_out[(*buffer_out_length)++] = 1;  // format ID
        str_length                         = strlen("BOLOS");
        buffer_out[(*buffer_out_length)++] = str_length;
        strcpy((char *) (&buffer_out[*buffer_out_length]), "BOLOS");
        *buffer_out_length += str_length;
        str_length                         = strlen(VERSION);
        buffer_out[(*buffer_out_length)++] = str_length;
        strcpy((char *) (&buffer_out[*buffer_out_length]), VERSION);
        *buffer_out_length += str_length;
        err = SWO_SUCCESS;
    }
#else   // !HAVE_BOLOS
    if (max_buffer_out_length >= 3) {
        buffer_out[(*buffer_out_length)++] = 1;  // format ID
        str_length
            = os_registry_get_current_app_tag(BOLOS_TAG_APPNAME,
                                              &buffer_out[(*buffer_out_length) + 1],
                                              max_buffer_out_length - *buffer_out_length - 3);
        buffer_out[(*buffer_out_length)++] = str_length;
        *buffer_out_length += str_length;
        str_length
            = os_registry_get_current_app_tag(BOLOS_TAG_APPVERSION,
                                              &buffer_out[(*buffer_out_length) + 1],
                                              max_buffer_out_length - *buffer_out_length - 3);
        buffer_out[(*buffer_out_length)++] = str_length;
        *buffer_out_length += str_length;
        buffer_out[(*buffer_out_length)++] = 1;
        buffer_out[(*buffer_out_length)++] = os_flags();
        err                                = SWO_SUCCESS;
    }
#endif  // !HAVE_BOLOS

    return err;
}

#if defined(HAVE_SEED_COOKIE)
static bolos_err_t get_seed_cookie(uint8_t *buffer_out, size_t *buffer_out_length)
{
    bolos_err_t err                   = SWO_CONDITIONS_NOT_SATISFIED;
    size_t      max_buffer_out_length = *buffer_out_length;

    *buffer_out_length = 0;
    if (os_global_pin_is_validated() == BOLOS_UX_OK) {
        if (max_buffer_out_length >= CX_SHA512_SIZE + 4) {
            buffer_out[(*buffer_out_length)++] = 0x01;
            bolos_bool_t seed_generated        = os_perso_seed_cookie(&buffer_out[2]);
            if (seed_generated == BOLOS_TRUE) {
                buffer_out[(*buffer_out_length)++] = CX_SHA512_SIZE;
                *buffer_out_length += CX_SHA512_SIZE;
            }
            else {
                buffer_out[(*buffer_out_length)++] = 0;
            }
            err = SWO_SUCCESS;
        }
    }

    return err;
}
#endif  // HAVE_SEED_COOKIE

#if defined(DEBUG_OS_STACK_CONSUMPTION)
static bolos_err_t get_stack_consumption(uint8_t  mode,
                                         uint8_t  stack_type,
                                         uint8_t *buffer_out,
                                         size_t  *buffer_out_length)
{
    bolos_err_t err    = SWO_CONDITIONS_NOT_SATISFIED;
    int         status = -1;

    *buffer_out_length = 0;
    if (stack_type == SYSCALL_STACK_TYPE) {
        status = os_stack_operations(mode);
    }
    else if (stack_type == APP_STACK_TYPE) {
        uint8_t  *st;
        uintptr_t stack_lowest;
        uintptr_t stack_current;
        uintptr_t stack_length;

        // Application stack is allocated between _stack (lowest address) and _estack (highest);
        // measure usage in this range based on the direct stack pointer value
        // to avoid corruption when called without its own stack frame.
        stack_lowest = (uintptr_t) &_stack;
        uintptr_t sp_val;
        __asm__ volatile("mov %0, sp" : "=r"(sp_val));
        stack_current = sp_val;
        stack_length  = (uintptr_t) &_estack - (uintptr_t) &_stack;
        switch (mode) {
            case MODE_INITIALIZATION:
                // We initialize the stack up from lowest address to the current location of the
                // stack pointer, except the canary. We do not call the dedicated function for this,
                // otherwise it might smash its own portion of stack.
                for (st = (unsigned char *) stack_lowest; st < (unsigned char *) stack_current;
                     st++) {
                    *st = OS_STACK_INIT_VALUE;
                }
                status = 0;
                break;

            case MODE_RETRIEVAL:
                // The goal is to output the length of the used stack since the last initialization.
                for (st = (unsigned char *) stack_lowest; st < (unsigned char *) stack_current;
                     st++) {
                    if (*st != OS_STACK_INIT_VALUE) {
                        break;
                    }
                }

                status = (int) (stack_lowest + stack_length - (uintptr_t) st + sizeof(char));
                break;

            default:
                // result is already initialized.
                break;
        }
    }
    if (status != -1) {
        U4BE_ENCODE(buffer_out, 0x00, status);
        *buffer_out_length += 4;
        err = SWO_SUCCESS;
    }
    return err;
}
#endif  // DEBUG_OS_STACK_CONSUMPTION

#if defined(HAVE_LEDGER_PKI)
static bolos_err_t pki_load_certificate(uint8_t *buffer, size_t buffer_len, uint8_t key_usage)
{
    bolos_err_t              err = SWO_CONDITIONS_NOT_SATISFIED;
    cx_ecfp_384_public_key_t public_key;

    err = os_pki_load_certificate(key_usage, buffer, buffer_len, NULL, NULL, &public_key);
    if (err == 0) {
        err = SWO_SUCCESS;
    }
    explicit_bzero(&public_key, sizeof(cx_ecfp_384_public_key_t));

    return err;
}
#endif  // HAVE_LEDGER_PKI

/* Exported functions --------------------------------------------------------*/
bolos_err_t os_io_handle_default_apdu(uint8_t                  *buffer_in,
                                      size_t                    buffer_in_length,
                                      uint8_t                  *buffer_out,
                                      size_t                   *buffer_out_length,
                                      os_io_apdu_post_action_t *post_action)
{
    bolos_err_t err = SWO_CONDITIONS_NOT_SATISFIED;

    if (!buffer_in || buffer_in_length == 0 || !buffer_out || !buffer_out_length) {
        return *post_action;
    }
    // Every case below assumes at least a 4-byte header (CLA/INS/P1/P2).
    // Without this guard, P1/P2 reads (and worse, Lc/data reads in some cases)
    // would access bytes past the actually-received APDU.
    if (buffer_in_length < APDU_OFF_LC) {
        return SWO_WRONG_LENGTH;
    }
    if (post_action) {
        *post_action = OS_IO_APDU_POST_ACTION_NONE;
    }

    if (DEFAULT_APDU_CLA == buffer_in[APDU_OFF_CLA]) {
        PRINTF("[DEFAULT_APDU] => CLA=%02x, INS=%02x (%s), P1=%02x, P2=%02x, LC=%02x, CDATA=%.*h\n",
               buffer_in[APDU_OFF_CLA],
               buffer_in[APDU_OFF_INS],
               DEFAULT_APDU_INS_STR(buffer_in[APDU_OFF_INS]),
               buffer_in[APDU_OFF_P1],
               buffer_in[APDU_OFF_P2],
               buffer_in[APDU_OFF_LC],
               buffer_in[APDU_OFF_LC],
               &buffer_in[APDU_OFF_DATA]);
        switch (buffer_in[APDU_OFF_INS]) {
            case DEFAULT_APDU_INS_GET_VERSION:
                if (buffer_in[APDU_OFF_P1] == 0 && buffer_in[APDU_OFF_P2] == 0) {
                    err = get_version(buffer_out, buffer_out_length);
                }
                else {
                    err = SWO_INVALID_CLA;
                    goto end;
                }
                break;

#if defined(HAVE_SEED_COOKIE)
            case DEFAULT_APDU_INS_GET_SEED_COOKIE:
                if (buffer_in[APDU_OFF_P1] == 0 && buffer_in[APDU_OFF_P2] == 0) {
                    err = get_seed_cookie(buffer_out, buffer_out_length);
                }
                else {
                    err = SWO_INVALID_CLA;
                    goto end;
                }
                break;
#endif  // HAVE_SEED_COOKIE

#if defined(DEBUG_OS_STACK_CONSUMPTION)
            case DEFAULT_APDU_INS_STACK_CONSUMPTION:
                if ((buffer_in[APDU_OFF_P1] > MODE_RETRIEVAL)
                    || (buffer_in[APDU_OFF_P2] > APP_STACK_TYPE)) {
                    err = SWO_WRONG_P1_P2;
                    goto end;
                }
                // Case-1 APDU (no Lc) is equivalent to Lc=0. Bounds-check
                // before reading APDU_OFF_LC, otherwise the result depends on
                // whatever stale byte sits in G_io_rx_buffer past the
                // actually-received APDU bytes - which differs per app and
                // returns SWO_INCORRECT_P3_LENGTH (0x6c00) non-deterministically
                // for `CLA INS P1 P2` with no Le.
                if (buffer_in_length <= APDU_OFF_LC || buffer_in[APDU_OFF_LC] == 0) {
                    err = get_stack_consumption(buffer_in[APDU_OFF_P1],
                                                buffer_in[APDU_OFF_P2],
                                                buffer_out,
                                                buffer_out_length);
                }
                else {
                    err = SWO_INCORRECT_P3_LENGTH;
                    goto end;
                }
                break;
#endif  // DEBUG_OS_STACK_CONSUMPTION

            case DEFAULT_APDU_INS_APP_EXIT:
                if (buffer_in[APDU_OFF_P1] == 0 && buffer_in[APDU_OFF_P2] == 0) {
                    *buffer_out_length = 0;
#if !defined(HAVE_BOLOS)
                    if (post_action) {
                        *post_action = OS_IO_APDU_POST_ACTION_EXIT;
                    }
#endif  // !HAVE_BOLOS
                    err = SWO_SUCCESS;
                }
                else {
                    err = SWO_INVALID_CLA;
                    goto end;
                }
                break;

#if defined(HAVE_DEFAULT_APDU_INFO_AND_SETTINGS)
            case DEFAULT_APDU_INS_INFO_AND_SETTINGS:
                if (buffer_in[APDU_OFF_P1] == 0 && buffer_in[APDU_OFF_P2] == 0) {
                    *buffer_out_length = 0;
                    // only when the app is idle, not to interrupt another flow
                    err = nbgl_useCaseShowInfoAndSettings(0) ? SWO_SUCCESS
                                                             : SWO_CONDITIONS_NOT_SATISFIED;
                }
                else {
                    err = SWO_WRONG_P1_P2;
                }
                break;
#endif  // HAVE_DEFAULT_APDU_INFO_AND_SETTINGS

#if defined(HAVE_LEDGER_PKI)
            case DEFAULT_APDU_INS_LOAD_CERTIFICATE:
                // Reject case-1 / truncated APDUs: the loader needs a real Lc
                // plus Lc bytes of payload. Without these guards, Lc and data
                // would be read from uninitialized G_io_rx_buffer past the
                // actually-received APDU.
                if (buffer_in_length <= APDU_OFF_LC
                    || buffer_in_length
                           < (size_t) APDU_OFF_DATA + (size_t) buffer_in[APDU_OFF_LC]) {
                    err = SWO_INCORRECT_P3_LENGTH;
                    goto end;
                }
                *buffer_out_length = 0;
                err                = pki_load_certificate(
                    &buffer_in[APDU_OFF_DATA], buffer_in[APDU_OFF_LC], buffer_in[APDU_OFF_P1]);
                break;
#endif  // HAVE_LEDGER_PKI

#if defined(HAVE_ADDRESS_BOOK)
            case DEFAULT_APDU_INS_ADDRESS_BOOK:
                // Same bounds discipline as LOAD_CERTIFICATE above.
                if (buffer_in_length <= APDU_OFF_LC
                    || buffer_in_length
                           < (size_t) APDU_OFF_DATA + (size_t) buffer_in[APDU_OFF_LC]) {
                    err = SWO_INCORRECT_P3_LENGTH;
                    goto end;
                }
                *buffer_out_length = 0;
                err                = addr_book_handle_apdu(&buffer_in[APDU_OFF_DATA],
                                            buffer_in[APDU_OFF_LC],
                                            buffer_in[APDU_OFF_P1],
                                            buffer_in[APDU_OFF_P2]);
                break;
#endif  // HAVE_ADDRESS_BOOK

#if defined(HAVE_TX_CHECK_APDU)
            case DEFAULT_APDU_INS_TRANSACTION_CHECK: {
                // The opt-in request carries no data: Lc is optional.
                size_t data_length = 0;
                if (buffer_in_length > APDU_OFF_LC) {
                    data_length = buffer_in[APDU_OFF_LC];
                    if (buffer_in_length < (size_t) APDU_OFF_DATA + data_length) {
                        err = SWO_INCORRECT_P3_LENGTH;
                        goto end;
                    }
                }
                err = tx_check_handle_apdu(&buffer_in[APDU_OFF_DATA],
                                           data_length,
                                           buffer_in[APDU_OFF_P1],
                                           buffer_in[APDU_OFF_P2],
                                           buffer_out,
                                           buffer_out_length);
                break;
            }
#endif  // HAVE_TX_CHECK_APDU

#if defined(HAVE_GATING_APDU)
            case DEFAULT_APDU_INS_GATING:
                // Same bounds discipline as LOAD_CERTIFICATE above.
                if (buffer_in_length <= APDU_OFF_LC
                    || buffer_in_length
                           < (size_t) APDU_OFF_DATA + (size_t) buffer_in[APDU_OFF_LC]) {
                    err = SWO_INCORRECT_P3_LENGTH;
                    goto end;
                }
                *buffer_out_length = 0;
                err                = gating_handle_apdu(&buffer_in[APDU_OFF_DATA],
                                         buffer_in[APDU_OFF_LC],
                                         buffer_in[APDU_OFF_P1],
                                         buffer_in[APDU_OFF_P2]);
                break;
#endif  // HAVE_GATING_APDU

            default:
                err = SWO_INVALID_CLA;
                goto end;
                break;
        }
    }

end:
    return err;
}
