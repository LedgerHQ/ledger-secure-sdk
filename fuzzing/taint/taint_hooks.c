/* Comparison and branch hooks of a taint build (taint_build.py), compiled
 * without DataFlowSanitizer: its custom ABI hands them the label of each
 * operand, and -dfsan-conditional-callbacks the label of each branch, switch
 * and select condition, so a test of a flag counts as well as a comparison.
 *
 * For each site (its return address), the union of the labels its operands
 * carried is written to $TAINT_OUT when the process ends, crash included: one
 * "<offset in the executable, hex> <labels>" line per site that tested a
 * labelled value. The same labels also go to the call sites of the CALLERS
 * functions up the stack, one "c <offset> <labels>" line each: what the
 * functions a line calls compared, for a line that tests what one returns
 * (if (!is_zeroes_buffer(...))), which carries no label of its own. */

#define _GNU_SOURCE
#include <link.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint8_t dfsan_label;

#define SITES   65536
#define CALLERS 3

struct table {
    uintptr_t pc[SITES];
    uint8_t   labels[SITES];
};

static struct table sites, calls;

static void note(struct table *t, uintptr_t pc, dfsan_label labels)
{
    size_t h = (size_t) ((pc * 0x9E3779B97F4A7C15ull) >> 48) % SITES;
    for (size_t n = 0; n < SITES; n++, h = (h + 1) % SITES) {
        if (t->pc[h] == pc || t->pc[h] == 0) {
            t->pc[h] = pc;
            t->labels[h] |= labels;
            return;
        }
    }
}

extern void *__libc_stack_end;

/* fp is the hook's frame (this file keeps frame pointers, the -O0 build too):
 * fp[0] the frame of the function that tested, fp[1] the test. Each saved
 * frame pointer leads one function up while it lies higher on the stack; one
 * that does not (a caller built without frame pointers) ends the walk. A call
 * site is noted one byte before its return address: after a call whose result
 * is unused, the next instruction is already the next line's. */
static void hit(uintptr_t *fp, dfsan_label labels)
{
    if (!labels) {
        return;
    }
    note(&sites, fp[1], labels);
    for (int d = 0; d < CALLERS; d++) {
        uintptr_t *up = (uintptr_t *) fp[0];
        if (up <= fp || (void *) up >= __libc_stack_end) {
            return;
        }
        fp = up;
        note(&calls, fp[1] - 1, labels);
    }
}

#define HIT(labels) hit((uintptr_t *) __builtin_frame_address(0), labels)

/* trace-cmp instruments nothing without a coverage mode: the build adds
 * trace-pc-guard (the one dfsan_abilist.txt lists as uninstrumented), whose
 * edges nothing counts. */
void __sanitizer_cov_trace_pc_guard_init(uint32_t *start, uint32_t *stop)
{
    (void) start;
    (void) stop;
}
void __sanitizer_cov_trace_pc_guard(uint32_t *guard)
{
    (void) guard;
}

#define CMP(name, type)                                                                      \
    void __dfsw___sanitizer_cov_trace_##name(type a, type b, dfsan_label la, dfsan_label lb) \
    {                                                                                        \
        (void) a;                                                                            \
        (void) b;                                                                            \
        HIT(la | lb);                                                                        \
    }
CMP(cmp1, uint8_t)
CMP(cmp2, uint16_t)
CMP(cmp4, uint32_t)
CMP(cmp8, uint64_t)
CMP(const_cmp1, uint8_t)
CMP(const_cmp2, uint16_t)
CMP(const_cmp4, uint32_t)
CMP(const_cmp8, uint64_t)

void __dfsw___sanitizer_cov_trace_switch(uint64_t    v,
                                         uint64_t   *cases,
                                         dfsan_label lv,
                                         dfsan_label lc)
{
    (void) v;
    (void) cases;
    (void) lc;
    HIT(lv);
}

void dfsan_set_conditional_callback(void (*callback)(dfsan_label label, uint32_t origin));

/* The runtime's __dfsan_conditional_callback tail-calls this one, so its
 * frame sits right on the branch's. */
static void on_branch(dfsan_label label, uint32_t origin)
{
    (void) origin;
    HIT(label);
}

static uintptr_t exe_base;

static int first_object(struct dl_phdr_info *info, size_t size, void *data)
{
    (void) size;
    (void) data;
    exe_base = info->dlpi_addr;
    return 1;
}

static void dump_table(FILE *out, const char *tag, const struct table *t)
{
    for (size_t i = 0; i < SITES; i++) {
        if (t->pc[i]) {
            fprintf(out, "%s%lx %u\n", tag, (unsigned long) (t->pc[i] - exe_base), t->labels[i]);
        }
    }
}

static void dump(void)
{
    static int  done;
    const char *path = getenv("TAINT_OUT");
    FILE       *out;
    if (done || path == NULL || (out = fopen(path, "w")) == NULL) {
        return;
    }
    done = 1;
    dl_iterate_phdr(first_object, NULL);
    dump_table(out, "", &sites);
    dump_table(out, "c ", &calls);
    fclose(out);
}

static void on_crash(int sig)
{
    dump();
    signal(sig, SIG_DFL);
    raise(sig);
}

__attribute__((constructor)) static void taint_hooks_init(void)
{
    static const int sigs[] = {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE};
    atexit(dump);
    dfsan_set_conditional_callback(on_branch);
    for (size_t i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) {
        signal(sigs[i], on_crash);
    }
}
