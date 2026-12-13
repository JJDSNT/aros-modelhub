/* Host test implementation of the core SHA-256 interface. */
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/sha.h>

#include "../../src/core/core.h"

_Static_assert(sizeof(SHA256_CTX) <= sizeof(pas_sha256_ctx), "context storage");

int pas_sha256_init(pas_sha256_ctx *ctx)
{
    return SHA256_Init((SHA256_CTX *)ctx) == 1 ? 0 : -1;
}

int pas_sha256_update(pas_sha256_ctx *ctx, const void *data, size_t bytes)
{
    return SHA256_Update((SHA256_CTX *)ctx, data, bytes) == 1 ? 0 : -1;
}

int pas_sha256_final(pas_sha256_ctx *ctx, uint8_t digest[PAS_DIGEST_BYTES])
{
    return SHA256_Final(digest, (SHA256_CTX *)ctx) == 1 ? 0 : -1;
}

void pas_sha256_free(pas_sha256_ctx *ctx)
{
    (void)ctx;
}

int pas_sha256(const void *data, size_t bytes, uint8_t digest[PAS_DIGEST_BYTES])
{
    pas_sha256_ctx ctx;
    if (pas_sha256_init(&ctx) || pas_sha256_update(&ctx, data, bytes))
        return -1;
    return pas_sha256_final(&ctx, digest);
}
