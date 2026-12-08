#pragma once
/**
 * @file fuzz_host_mem.h
 * @brief The block table of the host allocator (mock/alloc/host_mem_alloc.c).
 *
 * The table has to outlive the input: the blocks an input leaves live are
 * freed at the next reset, by the app's teardown or by mem_init(). Absolution
 * samples and resets every global a sampled file defines or declares, which
 * would lose those blocks, and a sampled table would let the fuzzer forge the
 * pointers that reach free(). So the table is a local static of
 * fuzz_host_mem_chunks() in fuzzing/src/fuzz_host_mem.c, a harness-side file
 * linked into <target>_hostmem and sym_<target> only and never sampled.
 */

#include <stddef.h>

#define FUZZ_HOST_MEM_MAX_CHUNKS 512  ///< Live blocks the host allocator tracks.

/** @brief One host allocator block. */
typedef struct {
    void  *ptr;   ///< The malloc() block, NULL in a free slot.
    size_t size;  ///< Its size in bytes.
} fuzz_host_chunk_t;

/**
 * @brief The table, @ref FUZZ_HOST_MEM_MAX_CHUNKS slots.
 *
 * Targets without fuzz_host_mem.c link a weak default that returns NULL: they
 * keep lib_alloc and never call the host allocator.
 */
fuzz_host_chunk_t *fuzz_host_mem_chunks(void);
