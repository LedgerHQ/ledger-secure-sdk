/* KLEE-only: hash updates with a concrete length.
 *
 * A symbolic update length stays in the context (sha3's blen += len), so the next
 * update copies to a symbolic offset inside it, and from then on every read of the
 * context, ctx->info included, is a symbolic pointer the solver has to resolve.
 *
 * A symbolic length forks once. The path that takes the value KLEE picks (its
 * seed's) hashes exactly that. The other path, any other length, keeps len
 * symbolic for the app but hashes a concrete stand-in length it allows: its digest
 * is not the native one, which only matters where a digest is compared, and an
 * over-read is still caught by touching the last byte the app asked to hash.
 *
 * These override the SDK's definitions in the symbolic build's mock tier. Both are
 * needed: cx_hash.c inlines cx_hash_update into cx_hash_no_throw at -O1, so the
 * cx_hash_no_throw below repeats the SDK body around the concretized update.
 * Native builds compile this file to nothing.
 */

#if defined(ABSOLUTION_KLEE) && defined(HAVE_HASH)

#include <stddef.h>
#include <stdint.h>

#include "cx.h"
#include "cx_errors.h"
#include "errors.h"

unsigned klee_is_symbolic(uintptr_t n);
uint64_t klee_get_value_i64(uint64_t expr);

static size_t hashed_len(const uint8_t *data, size_t len)
{
    if (!klee_is_symbolic(len)) {
        return len;
    }
    /* volatile: without it KLEE's --optimize reads "len == value ? value : len"
     * as len and the update stays symbolic. */
    volatile size_t value = (size_t) klee_get_value_i64(len);
    if (len == value) {
        return value;
    }
    /* NULL data is the SDK's own error path (CX_INVALID_PARAMETER), not a read. */
    if (data != NULL && len != 0) {
        (void) *(const volatile uint8_t *) (data + len - 1);
    }
    return (size_t) klee_get_value_i64(len);
}

cx_err_t cx_hash_update(cx_hash_t *ctx, const uint8_t *data, size_t len)
{
    const cx_hash_info_t *info = ctx->info;
    return info->update_func(ctx, data, hashed_len(data, len));
}

cx_err_t cx_hash_no_throw(cx_hash_t     *hash,
                          uint32_t       mode,
                          const uint8_t *in,
                          size_t         len,
                          uint8_t       *out,
                          size_t         out_len)
{
    unsigned int digest_len;
    cx_err_t     error;

    digest_len = (unsigned int) cx_hash_get_size(hash);
    CX_CHECK(cx_hash_update(hash, in, len));

    if (mode & CX_LAST) {
        if (out_len < digest_len) {
            return INVALID_PARAMETER;
        }
        CX_CHECK(cx_hash_final(hash, out));
    }

end:
    return error;
}

#endif /* ABSOLUTION_KLEE && HAVE_HASH */
