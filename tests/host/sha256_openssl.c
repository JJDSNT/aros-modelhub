/* Host test implementation of the core SHA-256 interface. */
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/sha.h>

#include "../../src/core/core.h"

_Static_assert(sizeof(SHA256_CTX) <= sizeof(mh_sha256_ctx), "context storage");

int mh_sha256_init(mh_sha256_ctx *ctx)
{
    return SHA256_Init((SHA256_CTX *)ctx) == 1 ? 0 : -1;
}

int mh_sha256_update(mh_sha256_ctx *ctx, const void *data, size_t bytes)
{
    return SHA256_Update((SHA256_CTX *)ctx, data, bytes) == 1 ? 0 : -1;
}

int mh_sha256_final(mh_sha256_ctx *ctx, uint8_t digest[MH_DIGEST_BYTES])
{
    return SHA256_Final(digest, (SHA256_CTX *)ctx) == 1 ? 0 : -1;
}

void mh_sha256_free(mh_sha256_ctx *ctx)
{
    (void)ctx;
}

int mh_sha256(const void *data, size_t bytes, uint8_t digest[MH_DIGEST_BYTES])
{
    mh_sha256_ctx ctx;
    if (mh_sha256_init(&ctx) || mh_sha256_update(&ctx, data, bytes))
        return -1;
    return mh_sha256_final(&ctx, digest);
}
