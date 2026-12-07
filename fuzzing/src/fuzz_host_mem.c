/**
 * @file fuzz_host_mem.c
 * @brief The host allocator's block table, out of Absolution's reach.
 *
 * Harness-side: never sampled or reset, see fuzz_host_mem.h.
 */

#include "fuzz_host_mem.h"

fuzz_host_chunk_t *fuzz_host_mem_chunks(void)
{
    static fuzz_host_chunk_t chunks[FUZZ_HOST_MEM_MAX_CHUNKS];
    return chunks;
}
