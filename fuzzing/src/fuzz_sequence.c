/**
 * @file fuzz_sequence.c
 * @brief The SDK-owned session loop; see fuzz_sequence.h.
 *
 * Linked into every target ledger_harness_add_app() creates, for both engines:
 * libFuzzer calls ledger_harness_entry() from the generated fuzzer.c, KLEE from
 * the generated symbolic.c. Nothing here depends on the engine, except the
 * seed masks of a seeded KLEE run (absolution_sym_prepare()).
 */

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz_defs.h"
#include "fuzz_oracle.h"
#include "fuzz_secret.h"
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
        /* Whole buffer: the response length does not come back from app_handle(). */
        fuzz_secret_check_buffer("the APDU response", G_io_tx_buffer, sizeof(G_io_tx_buffer));
        fuzz_secret_end_step();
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

#if defined(ABSOLUTION_KLEE) && defined(FUZZ_SYM_SEED_MASKS)
void klee_make_symbolic(void *addr, size_t nbytes, const char *name);

/**
 * @brief LEDGER_SYM_SEED_MASKS: keep only the bytes a seed's mask names symbolic.
 *
 * Each seed carries a second KLEE object, fuzz_sym_mask, one bit per byte of
 * the input (prefix included, least significant bit first); input_to_ktest.py
 * --windows writes it. Every byte whose bit is clear takes the seed's value,
 * so KLEE replays the session at concrete speed and forks only on the bytes
 * the mask keeps. The seed writer leaves step selectors, lengths and TLV
 * framing out of the mask, so the session keeps the shape the seed gave it.
 * Absolution's driver calls this before it copies the prefix into the
 * globals, so they take the seed's values too. Without seeds every byte would
 * take an arbitrary value, which is why only seeded runs build this.
 */
void absolution_sym_prepare(uint8_t *input, size_t globals_size, size_t apdu_size)
{
    const size_t n         = globals_size + apdu_size;
    const size_t mask_size = (n + 7) / 8;
    /* klee_make_symbolic() needs an object of exactly the mask's size. */
    uint8_t *mask = malloc(mask_size);
    if (mask == NULL) {
        return;
    }
    klee_make_symbolic(mask, mask_size, "fuzz_sym_mask");
    /* Written back, so every later read of the mask is concrete. */
    for (size_t i = 0; i < mask_size; i++) {
        mask[i] = (uint8_t) fuzz_sym_concrete(mask[i]);
    }
    for (size_t i = 0; i < n; i++) {
        if (!((mask[i / 8] >> (i % 8)) & 1)) {
            input[i] = (uint8_t) fuzz_sym_concrete(input[i]);
        }
    }
    free(mask);
}
#endif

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
    /* A shadow that unwound through os_sched_exit() ends here. */
    fuzz_secret_end_step();
    return 0;
}
