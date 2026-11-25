/**
 * @file fuzz_sequence.c
 * @brief The SDK-owned session loop; see fuzz_sequence.h.
 *
 * Linked into every sequence target ledger_harness_add_app() creates: libFuzzer
 * calls ledger_harness_entry() from the generated fuzzer.c.
 */

#include <setjmp.h>
#include <string.h>

#include "fuzz_defs.h"
#include "fuzz_oracle.h"
#include "fuzz_sequence.h"
#include "os_io.h" /* G_io_tx_buffer */

const uint8_t *fuzz_app_header = NULL;

/** @brief Encode one short APDU the way a host sends it (Lc always present). */
static void fuzz_encode_apdu(fuzz_step_t   *step,
                             uint8_t        cla,
                             uint8_t        ins,
                             uint8_t        p1,
                             uint8_t        p2,
                             const uint8_t *data,
                             size_t         lc)
{
    if (lc > 255) {
        lc = 255;
    }
    step->apdu[0] = cla;
    step->apdu[1] = ins;
    step->apdu[2] = p1;
    step->apdu[3] = p2;
    step->apdu[4] = (uint8_t) lc;
    if (lc > 0) {
        memcpy(step->apdu + 5, data, lc);
    }
    step->apdu_len = 5 + lc;
}

/** @brief Copy fixed APDU bytes (raw lane, setup steps) into the step. */
static void fuzz_copy_apdu(fuzz_step_t *step, const uint8_t *bytes, size_t len)
{
    if (len > sizeof(step->apdu)) {
        len = sizeof(step->apdu);
    }
    if (len > 0) {
        memcpy(step->apdu, bytes, len);
    }
    step->apdu_len = len;
}

static void fuzz_dispatch(fuzz_step_t *step)
{
    uint16_t sw  = 0;
    step->parsed = apdu_parser(&step->cmd, step->apdu, step->apdu_len);
    /* A host APDU the parser rejects never reaches the app on device either. */
    if (step->parsed) {
        fuzz_env_crypto_failed = 0;
        fuzz_oracle_begin_step();
        fuzz_io_reset_sw();
        sw = app_handle(step);
        if (fuzz_oracle_status_matches_sw) {
            fuzz_oracle_check_status(fuzz_io_last_sw());
        }
    }
    fuzz_trace_step(step, sw);
}

/** @brief Read the next step from @p cur and run it (as several APDUs if chunked). */
static void fuzz_run_step(fuzz_cursor_t *cur, unsigned index)
{
    fuzz_frame_t   frame;
    fuzz_step_t    step;
    const uint8_t *p        = cur->ptr;
    size_t         consumed = fuzz_frame_step(p, cur->left, &frame);
    const uint8_t *body     = (frame.body_len > 0) ? p + frame.body_off : NULL;

    cur->ptr += consumed;
    cur->left -= consumed;

    memset(&step, 0, sizeof(step));
    step.index    = index;
    step.spec     = frame.spec;
    step.body     = body;
    step.body_len = frame.body_len;

    const fuzz_cmd_t *spec = frame.spec;
    if (spec == NULL) {
        fuzz_copy_apdu(&step, body, frame.body_len);
        fuzz_dispatch(&step);
        return;
    }

    uint8_t p1 = fuzz_pick_p(spec->p1_values, spec->p1_count, consumed > 1 ? p[1] : 0);
    uint8_t p2 = fuzz_pick_p(spec->p2_values, spec->p2_count, consumed > 2 ? p[2] : 0);
    if (!(spec->flags & FUZZ_CMD_HAS_DATA)) {
        fuzz_encode_apdu(&step, spec->cla, spec->ins, p1, p2, NULL, 0);
        fuzz_dispatch(&step);
        return;
    }
    if (!spec->chunked || frame.body_len <= 255) {
        fuzz_encode_apdu(&step, spec->cla, spec->ins, p1, p2, body, frame.body_len);
        fuzz_dispatch(&step);
        return;
    }
    for (size_t off = 0; off < frame.body_len; off += 255) {
        size_t n = frame.body_len - off;
        if (n > 255) {
            n = 255;
        }
        memset(&step, 0, sizeof(step));
        step.index    = index;
        step.spec     = spec;
        step.body     = body + off;
        step.body_len = n;
        fuzz_encode_apdu(&step,
                         spec->cla,
                         spec->ins,
                         (off == 0) ? spec->chunk_p1_first : spec->chunk_p1_next,
                         p2,
                         step.body,
                         n);
        fuzz_dispatch(&step);
    }
}

/** @brief Replay the manifest's setup APDUs before the fuzzed steps. */
static void fuzz_scenario_run(void)
{
    fuzz_step_t step;
    for (size_t i = 0; i < fuzz_setup_count; i++) {
        memset(&step, 0, sizeof(step));
        step.index = FUZZ_SETUP_STEP;
        fuzz_copy_apdu(&step, fuzz_setup_table[i].bytes, fuzz_setup_table[i].len);
        fuzz_dispatch(&step);
    }
}

static void fuzz_run(const uint8_t *data, size_t size)
{
    fuzz_cursor_t cur = {.ptr = data, .left = size};
    uint8_t       env_raw[FUZZ_ENV_LEN];

    fuzz_take_bytes(&cur, env_raw, sizeof(env_raw));
    fuzz_env_load(&fuzz_env, env_raw);
    fuzz_oracle_begin_input();

    size_t header_len = fuzz_app_header_len;
    fuzz_app_header   = fuzz_take_span(&cur, &header_len);

    fuzz_app_reset();
    /* After the reset, which may reinitialise the app's settings storage. */
    fuzz_settings_apply(&fuzz_env);

    fuzz_scenario_run();

    for (unsigned i = 0; i < FUZZ_MAX_STEPS && cur.left > 0; i++) {
        fuzz_run_step(&cur, i);
    }
}

static void fuzz_run_cleanup(void)
{
    fuzz_app_cleanup();
    fuzz_app_header = NULL;
    try_context_set(NULL);
    memset(&fuzz_exit_jump_ctx, 0, sizeof(fuzz_exit_jump_ctx));
}

int ledger_harness_entry(const uint8_t *data, size_t size)
{
    fuzz_selftest_canary();

    if (size < FUZZ_ENV_LEN + fuzz_app_header_len) {
        return -1;
    }

    /* os_sched_exit() / os_lib_end() / app_exit() unwind here. */
    try_context_set(&fuzz_exit_jump_ctx);
    if (sigsetjmp(fuzz_exit_jump_ctx.jmp_buf, 1) == 0) {
        fuzz_run(data, size);
    }
    fuzz_run_cleanup();
    return 0;
}
