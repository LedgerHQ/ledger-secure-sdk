/**
 * @file host_mem_alloc.c
 * @brief lib_alloc backed by the host allocator, for bug detection.
 *
 * The real mem_alloc() carves chunks out of one static pool, so an overflow
 * from one chunk into the next is invisible to ASan, and under KLEE a symbolic
 * size turns its chunk walk into address-resolution queries over the whole
 * pool. Here every chunk is its own malloc() block: ASan reports the overflow
 * or use-after-free at the faulting access, and KLEE gets concrete addresses
 * and reports the same bugs as memory errors.
 *
 * Reached through -Wl,--wrap=mem_* in the <target>_hostmem fuzz variant, and
 * through the IR rename of __wrap_X to X in the symbolic build (see
 * ledger_harness_harden_sym_target()). The arena variant keeps the real allocator, so
 * pool-exhaustion paths stay covered.
 *
 * Like the real mem_free(), freeing a pointer this allocator does not own is
 * ignored: Absolution can restore a stale pointer from the prefix, and app
 * cleanup code frees it.
 *
 * The block table is not in this file: see fuzz_host_mem.h.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz_host_mem.h"
#include "mem_alloc.h"

static int host_mem_ctx;

__attribute__((weak)) fuzz_host_chunk_t *fuzz_host_mem_chunks(void)
{
    return NULL;
}

static fuzz_host_chunk_t *host_find(const void *ptr)
{
    fuzz_host_chunk_t *chunks = fuzz_host_mem_chunks();
    for (size_t i = 0; i < FUZZ_HOST_MEM_MAX_CHUNKS; i++) {
        if (ptr != NULL && chunks[i].ptr == ptr) {
            return &chunks[i];
        }
    }
    return NULL;
}

/* Called by app_mem_init() at every reset: drop the previous input's chunks. */
mem_ctx_t __wrap_mem_init(void *heap_start, size_t heap_size)
{
    (void) heap_start;
    (void) heap_size;
    fuzz_host_chunk_t *chunks = fuzz_host_mem_chunks();
    for (size_t i = 0; i < FUZZ_HOST_MEM_MAX_CHUNKS; i++) {
        free(chunks[i].ptr);
        chunks[i].ptr  = NULL;
        chunks[i].size = 0;
    }
    return (mem_ctx_t) &host_mem_ctx;
}

void *__wrap_mem_alloc(mem_ctx_t ctx, size_t nb_bytes)
{
    (void) ctx;
    fuzz_host_chunk_t *chunks = fuzz_host_mem_chunks();
    fuzz_host_chunk_t *slot   = NULL;
    for (size_t i = 0; slot == NULL && i < FUZZ_HOST_MEM_MAX_CHUNKS; i++) {
        if (chunks[i].ptr == NULL) {
            slot = &chunks[i];
        }
    }
    if (slot == NULL || nb_bytes == 0) {
        return NULL;
    }
    slot->ptr = malloc(nb_bytes);
    if (slot->ptr != NULL) {
        slot->size = nb_bytes;
    }
    return slot->ptr;
}

void __wrap_mem_free(mem_ctx_t ctx, void *ptr)
{
    (void) ctx;
    fuzz_host_chunk_t *chunk = host_find(ptr);
    if (chunk == NULL) {
        return;
    }
    free(chunk->ptr);
    chunk->ptr  = NULL;
    chunk->size = 0;
}

void *__wrap_mem_realloc(mem_ctx_t ctx, void *ptr, size_t size)
{
    if (ptr == NULL) {
        return __wrap_mem_alloc(ctx, size);
    }
    fuzz_host_chunk_t *chunk = host_find(ptr);
    if (chunk == NULL) {
        return NULL;
    }
    /* As lib_alloc's mem_realloc(): a zero size frees the block. */
    if (size == 0) {
        __wrap_mem_free(ctx, ptr);
        return NULL;
    }
    void *grown = __wrap_mem_alloc(ctx, size);
    if (grown == NULL) {
        return NULL;
    }
    memcpy(grown, chunk->ptr, chunk->size < size ? chunk->size : size);
    __wrap_mem_free(ctx, ptr);
    return grown;
}
