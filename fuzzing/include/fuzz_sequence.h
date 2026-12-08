#pragma once
/**
 * @file fuzz_sequence.h
 * @brief The app harness: one input is a session of APDUs.
 *
 * The SDK owns the loop; an app supplies two functions:
 *
 *     void     fuzz_app_reset(void);                 // per-input state setup
 *     uint16_t app_handle(const fuzz_step_t *step);  // run one APDU, return its SW
 *
 * and optionally fuzz_settings_apply() (see fuzz_env.h) and fuzz_app_cleanup().
 * The commands the harness may send come from the manifest's [[commands]]
 * table, generated at build time into @ref fuzz_cmd_table.
 *
 * ## Input layout
 *
 *     [ Absolution prefix ][ env ][ app header ][ step ][ step ] ...
 *
 * - env: @ref FUZZ_ENV_LEN bytes, see fuzz_env.h.
 * - app header: @ref fuzz_app_header_len bytes (manifest [harness].header_len,
 *   0 by default), exposed as @ref fuzz_app_header.
 * - step, structured lane (selector < @ref FUZZ_RAW_LANE_SEL):
 *
 *       [sel][p1][p2][len][body]        len is 2 bytes (LE) when the
 *                                       command's max_len exceeds 255
 *
 *   The command is @c fuzz_cmd_table[sel % fuzz_cmd_count]; P1/P2 index the
 *   command's value sets; the body (at most max_len bytes) becomes the APDU
 *   data, truncated to 255 bytes, or split into 255-byte APDUs (chunk P1s
 *   from the manifest) for a chunked command.
 * - step, raw lane (selector >= @ref FUZZ_RAW_LANE_SEL):
 *
 *       [sel][len][apdu bytes]          handed to apdu_parser() as they are
 *
 * At most @ref FUZZ_MAX_STEPS steps run per input.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "fuzz_cursor.h"
#include "fuzz_env.h"
#include "parser.h"      /* command_t, apdu_parser() */
#include "tlv_mutator.h" /* tlv_fuzz_config_t */

/** @brief Selectors at or above this value take the raw lane. */
#define FUZZ_RAW_LANE_SEL 0xF0
/** @brief Steps run per input, beyond which the rest of the input is ignored. */
#define FUZZ_MAX_STEPS    32
/** @brief Largest short APDU: header, Lc and 255 data bytes. */
#define FUZZ_APDU_MAX     (5 + 255)
/** @brief @ref fuzz_step_t::index of the manifest's setup steps. */
#define FUZZ_SETUP_STEP   0xFFFFFFFFu

#ifndef FUZZ_CMD_HAS_DATA
/** @ref fuzz_cmd_t flag: the command carries an APDU payload. */
#define FUZZ_CMD_HAS_DATA (1u << 0)
#endif

/** @brief One manifest [[commands]] entry, as generated into fuzz_cmd_table. */
typedef struct {
    const char              *name;
    uint8_t                  cla;
    uint8_t                  ins;
    const uint8_t           *p1_values;  ///< Allowed P1 values; NULL means any byte.
    uint8_t                  p1_count;
    const uint8_t           *p2_values;  ///< Allowed P2 values; NULL means any byte.
    uint8_t                  p2_count;
    uint16_t                 max_len;            ///< Body bytes a step may carry.
    uint8_t                  flags;              ///< FUZZ_CMD_* bits.
    const tlv_fuzz_config_t *tlv;                ///< Body grammar for the mutator; NULL if none.
    uint8_t                  tlv_length_prefix;  ///< Big-endian TLV length bytes before the TLV.
    bool                     chunked;            ///< Bodies over 255 bytes go out as several APDUs:
    uint8_t                  chunk_p1_first;     ///< P1 of the first one,
    uint8_t                  chunk_p1_next;      ///< P1 of the following ones.
} fuzz_cmd_t;

/** @brief A fixed APDU, e.g. a manifest setup step. */
typedef struct {
    const uint8_t *bytes;
    size_t         len;
} fuzz_apdu_bytes_t;

/** @brief One step of the session, as handed to app_handle(). */
typedef struct {
    unsigned          index;  ///< 0-based step number, or FUZZ_SETUP_STEP.
    const fuzz_cmd_t *spec;   ///< NULL on the raw lane and for setup steps.
    const uint8_t    *body;   ///< The step's bytes in the input.
    size_t            body_len;
    uint8_t           apdu[FUZZ_APDU_MAX];  ///< The APDU as a host would send it.
    size_t            apdu_len;
    bool              parsed;  ///< apdu_parser() accepted @ref apdu.
    command_t         cmd;     ///< apdu_parser() view of @ref apdu.
} fuzz_step_t;

/** @name Generated from the manifest (fuzz_commands.gen.c)
 * @{ */
extern const fuzz_cmd_t        fuzz_cmd_table[];
extern const size_t            fuzz_cmd_count;
extern const size_t            fuzz_app_header_len;
extern const fuzz_apdu_bytes_t fuzz_setup_table[];
extern const size_t            fuzz_setup_count;
/** [oracle].status_matches_sw: run fuzz_oracle_check_status() after every APDU. */
extern const bool fuzz_oracle_status_matches_sw;
/** @} */

/** @brief The app header of the current input, or NULL when it is empty. */
extern const uint8_t *fuzz_app_header;

/** @name App contract
 * @{ */
void     fuzz_app_reset(void);                 ///< Required (weak no-op default).
uint16_t app_handle(const fuzz_step_t *step);  ///< Required: dispatch one APDU, return SW.
void     fuzz_app_cleanup(void);               ///< Optional (weak no-op default).
/** @} */

/**
 * @brief Status word of the last response the app sent during the current
 *        APDU, or SWO_NO_RESPONSE when it sent none.
 *
 * For apps whose dispatcher returns io_send_sw()'s byte length rather than the
 * SW (the app-boilerplate shape): app_handle() can return this. The loop
 * resets it before each APDU.
 */
uint16_t fuzz_io_last_sw(void);
void     fuzz_io_reset_sw(void);

/**
 * @brief Run one input. The entry Absolution's generated driver calls.
 * @return 0 when run, -1 when too short to hold the env and app header.
 */
int ledger_harness_entry(const uint8_t *data, size_t size);

/** @brief Debug trace of one step (stderr when FUZZ_TRACE is set). */
void fuzz_trace_step(const fuzz_step_t *step, uint16_t sw);

/** @brief Deliberate one-byte APP_MEM overflow when FUZZ_SELFTEST_CANARY is set. */
void fuzz_selftest_canary(void);

/** @brief Pick P1/P2 from a value set; NULL set means the raw byte. */
static inline uint8_t fuzz_pick_p(const uint8_t *values, uint8_t count, uint8_t raw)
{
    if (values == NULL || count == 0) {
        return raw;
    }
    return values[raw % count];
}

#if defined(ABSOLUTION_KLEE)
uint64_t klee_get_value_i64(uint64_t expr);
void     klee_assume(uintptr_t condition);

/**
 * @brief Returns @p v. Under KLEE, one concrete value for it on this path.
 *
 * A concrete @p v costs nothing, and the optimizer cannot see through the call.
 * A symbolic one is fixed: klee_get_value() forks one path per value the seeds
 * hold, or picks one value without seeds.
 */
static inline size_t fuzz_sym_concrete(size_t v)
{
    const uint64_t c = klee_get_value_i64(v);
    klee_assume(v == c);
    return (size_t) c;
}
#else
#define fuzz_sym_concrete(v) (v)
#endif

/** @brief Where one step sits in the input. */
typedef struct {
    const fuzz_cmd_t *spec;       ///< NULL on the raw lane.
    size_t            len_off;    ///< Offset of the length field.
    size_t            len_bytes;  ///< 1, or 2 for long bodies.
    size_t            body_off;   ///< Offset of the body.
    size_t            body_len;   ///< Body bytes, clamped to max_len and to the input.
    size_t            total;      ///< Bytes the step consumes.
} fuzz_frame_t;

/**
 * @brief The framing the selector @p sel alone decides: spec, len_off and len_bytes.
 * @return The step's max body length.
 */
static inline size_t fuzz_frame_head(uint8_t sel, fuzz_frame_t *f)
{
    if (sel >= FUZZ_RAW_LANE_SEL || fuzz_cmd_count == 0) {
        f->len_off   = 1;
        f->len_bytes = 1;
        return 255;
    }
    /* Compare instead of indexing: under KLEE a symbolic index into the
     * table is a symbolic pointer the solver must resolve on every use;
     * this forks once per command and keeps each path's spec concrete.
     * The opaque compare stops KLEE's --optimize from replacing i by idx
     * and folding the loop back into fuzz_cmd_table[idx]. */
    size_t idx = sel % fuzz_cmd_count;
    for (size_t i = 0; i < fuzz_cmd_count; i++) {
        if (fuzz_sym_concrete(i) == idx) {
            f->spec = &fuzz_cmd_table[i];
            break;
        }
    }
    f->len_off   = 3;
    f->len_bytes = (f->spec->max_len > 255) ? 2 : 1;
    return f->spec->max_len;
}

/**
 * @brief Frame the step at @p p. Shared by the runtime and the mutator, so both
 *        always agree on where a step ends.
 * @return Bytes consumed (0 when @p left is 0).
 */
static inline size_t fuzz_frame_step(const uint8_t *p, size_t left, fuzz_frame_t *f)
{
    memset(f, 0, sizeof(*f));
    if (left == 0) {
        return 0;
    }

    const size_t max_len = fuzz_frame_head(p[0], f);
    f->body_off          = f->len_off + f->len_bytes;
    if (left <= f->body_off) {
        f->body_off = left;
        f->total    = left;
        return left;
    }

    size_t len = p[f->len_off];
    if (f->len_bytes == 2) {
        len |= (size_t) p[f->len_off + 1] << 8;
    }
    if (len > max_len) {
        len = max_len;
    }
    if (len > left - f->body_off) {
        len = left - f->body_off;
    }
    f->body_len = len;
    f->total    = f->body_off + len;
    return f->total;
}
