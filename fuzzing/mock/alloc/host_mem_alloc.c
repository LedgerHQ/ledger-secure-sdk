/**
 * @file host_mem_alloc.c
 * @brief lib_alloc backed by the host allocator, for bug detection.
 *
 * The real mem_alloc() carves chunks out of one static pool, so an overflow
 * from one chunk into the next is invisible to ASan. Here every chunk is its
 * own malloc() block: ASan reports the overflow or use-after-free at the
 * faulting access.
 *
 * Reached through -Wl,--wrap=mem_* in the <target>_hostmem fuzz variant. The
 * arena variant keeps the real allocator, so pool-exhaustion paths stay covered.
 *
 * Like the real mem_free(), freeing a pointer this allocator does not own is
 * ignored: Absolution can restore a stale pointer from the prefix, and app
 * cleanup code frees it.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "mem_alloc.h"

#define HOST_MEM_MAX_CHUNKS 512

typedef struct {
    void  *ptr;
    size_t size;
} host_chunk_t;

static host_chunk_t host_chunks[HOST_MEM_MAX_CHUNKS];
static int          host_mem_ctx;

static host_chunk_t *host_find(const void *ptr)
{
    for (size_t i = 0; i < HOST_MEM_MAX_CHUNKS; i++) {
        if (ptr != NULL && host_chunks[i].ptr == ptr) {
            return &host_chunks[i];
        }
    }
    return NULL;
}

/* Called by app_mem_init() at every reset: drop the previous input's chunks. */
mem_ctx_t __wrap_mem_init(void *heap_start, size_t heap_size)
{
    (void) heap_start;
    (void) heap_size;
    for (size_t i = 0; i < HOST_MEM_MAX_CHUNKS; i++) {
        free(host_chunks[i].ptr);
        host_chunks[i].ptr  = NULL;
        host_chunks[i].size = 0;
    }
    return (mem_ctx_t) &host_mem_ctx;
}

void *__wrap_mem_alloc(mem_ctx_t ctx, size_t nb_bytes)
{
    (void) ctx;
    host_chunk_t *slot = NULL;
    for (size_t i = 0; slot == NULL && i < HOST_MEM_MAX_CHUNKS; i++) {
        if (host_chunks[i].ptr == NULL) {
            slot = &host_chunks[i];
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
    host_chunk_t *chunk = host_find(ptr);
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
    host_chunk_t *chunk = host_find(ptr);
    if (chunk == NULL) {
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
