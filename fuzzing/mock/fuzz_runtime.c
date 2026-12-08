/**
 * @file fuzz_runtime.c
 * @brief Storage and weak defaults owned by the framework.
 *
 * @note fuzz_tail_ptr / fuzz_tail_len are the strong symbols that pull this
 * member out of the @c mock archive; the weak defaults below come along with
 * them. Weak symbols alone never force extraction, so keep them together.
 */

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "exceptions.h"
#include "fuzz_secret.h"
#include "os_io.h"  // os_io_tx_cmd
#include "os_task.h"
#include "main_std_app.h"  // NORETURN app_exit()
#include "mem_alloc.h"     // mem_init/mem_alloc, wrapped to host malloc in _hostmem
#include "status_words.h"  // SWO_NO_RESPONSE

/* Not taken from fuzz_defs.h: that header is also compiled into Absolution's
 * object library, where the include path for exceptions.h is not guaranteed. */
extern try_context_t fuzz_exit_jump_ctx;

/** Harness input published by fuzz_harness_entry(). */
const uint8_t *fuzz_tail_ptr = NULL;
size_t         fuzz_tail_len = 0;

/**
 * @brief On device this comes from the linker script; a host build has none.
 *
 * Read by io_legacy/src/os_io_legacy.c under HAVE_BOLOS_APP_STACK_CANARY. Kept
 * out of the fuzzable prefix via invariants/sdk-zero-symbols.txt.
 */
uint32_t app_stack_canary;

/** Status word of the last response sent; see fuzz_io_last_sw(). */
static uint16_t fuzz_io_sw = SWO_NO_RESPONSE;

/**
 * @brief The APDU transmit syscall, recording the response's status word.
 *
 * Every response leaves through here (io_send_response_buffers() ->
 * io_legacy_apdu_tx() -> os_io_tx_cmd()), so the SW is known even when the
 * app's dispatcher returns a byte length, or nothing because a review callback
 * replied. Replaces the generated weak stub, which also returned 0.
 *
 * The secret-flow check sees the bytes actually sent, from whichever buffer,
 * before the app erases them or unwinds.
 */
int os_io_tx_cmd(uint8_t        type,
                 const uint8_t *buffer,
                 unsigned short length,
                 unsigned int  *timeout_ms)
{
    (void) type;
    (void) timeout_ms;
    fuzz_secret_check_buffer("the APDU response", buffer, length);
    if (buffer != NULL && length >= 2) {
        fuzz_io_sw = (uint16_t) ((buffer[length - 2] << 8) | buffer[length - 1]);
    }
    return 0;
}

uint16_t fuzz_io_last_sw(void)
{
    return fuzz_io_sw;
}

void fuzz_io_reset_sw(void)
{
    fuzz_io_sw = SWO_NO_RESPONSE;
}

/**
 * @brief BSS zeroing, neutralised: it would erase the state Absolution just
 *        restored from the prefix.
 */
void __wrap_os_explicit_zero_BSS_segment(void) {}

/**
 * @brief explicit_bzero routed to a volatile store loop.
 *
 * MSan cannot see through the SDK's version, so a SANITIZER=memory campaign
 * reports use-of-uninitialised-value on every buffer it zeroed
 * (google/sanitizers#1507). The barrier keeps the store from being elided.
 */
void *__wrap_explicit_bzero(void *dst, size_t len)
{
    if (dst != NULL && len != 0) {
        for (size_t i = 0; i < len; i++) {
            ((volatile unsigned char *) dst)[i] = 0;
        }
    }
    __asm__ volatile("" ::: "memory");
    return dst;
}

/**
 * @brief Default app exit: unwind to the harness instead of leaving the process.
 *
 * Pairs with the sigsetjmp in fuzz_harness_entry(). Terminating here would end
 * the campaign with status 0 and libFuzzer would report nothing.
 */
__attribute__((weak)) NORETURN void app_exit(void)
{
    siglongjmp(fuzz_exit_jump_ctx.jmp_buf, 1);
    /* siglongjmp does not return; this satisfies NORETURN if it ever did. */
    __builtin_unreachable();
}

/**
 * @brief No-op PRINTF, weak so an app can supply a real logger.
 *
 * macros/exclude_macros.txt strips the SDK's PRINTF macro, leaving the calls to
 * resolve here.
 */
__attribute__((weak)) int PRINTF(const char *format, ...)
{
    (void) format;
    return 0;
}

/**
 * @brief Weak defaults for the optional app callbacks.
 *
 * They cannot live in fuzz_harness.h: a weak definition in a header lands in the
 * same TU as an app's own, which is a redefinition error rather than weak
 * resolution.
 */
__attribute__((weak)) void fuzz_app_cleanup(void) {}

/** @brief Nothing to re-establish per iteration; most stateless targets want this. */
__attribute__((weak)) void fuzz_app_reset(void) {}

/**
 * @brief Framework self-test: a deliberate one-byte APP_MEM overflow.
 *
 * ledger_harness_entry() calls this once when FUZZ_SELFTEST_CANARY is set.
 * In the <target>_hostmem build mem_alloc() is -Wl,--wrap'd to one host malloc()
 * per chunk, so the write one byte past the block hits an ASan redzone and the
 * process aborts; scripts/selftest.py asserts that abort. In the arena build
 * mem_alloc() carves from one static pool and the write is silently in-bounds,
 * so selftest only runs this against _hostmem. A no-crash there means the host
 * allocator wrapping regressed and APP_MEM bugs would go unseen (V-689).
 */
void fuzz_selftest_canary(void)
{
    if (getenv("FUZZ_SELFTEST_CANARY") == NULL) {
        return;
    }
    mem_ctx_t      ctx = mem_init(NULL, 64);
    volatile char *p   = mem_alloc(ctx, 8);
    if (p != NULL) {
        p[8] = 0x41; /* one past the 8-byte chunk */
    }
}
