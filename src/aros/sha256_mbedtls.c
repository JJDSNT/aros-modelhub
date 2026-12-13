/* Core SHA-256 interface on mbedcrypto from the pair's SDK (ISSUE-0001 D5). */
#include <mbedtls/sha256.h>

#include "../core/core.h"

_Static_assert(sizeof(mbedtls_sha256_context) <= sizeof(mh_sha256_ctx), "context storage");
_Static_assert(_Alignof(mbedtls_sha256_context) <= _Alignof(mh_sha256_ctx), "context alignment");

/* sha256.o needs only this from platform_util.o. Defining it here keeps the
 * rest of platform_util.o (gmtime, mbedtls_free) and with it the C runtime
 * allocator out of the library. */
void mbedtls_platform_zeroize(void *buffer, size_t length)
{
    volatile unsigned char *p = buffer;
    while (length--)
        *p++ = 0;
}

int mh_sha256_init(mh_sha256_ctx *ctx)
{
    mbedtls_sha256_init((mbedtls_sha256_context *)ctx);
    return mbedtls_sha256_starts((mbedtls_sha256_context *)ctx, 0) ? -1 : 0;
}

int mh_sha256_update(mh_sha256_ctx *ctx, const void *data, size_t bytes)
{
    return mbedtls_sha256_update((mbedtls_sha256_context *)ctx, data, bytes) ? -1 : 0;
}

int mh_sha256_final(mh_sha256_ctx *ctx, uint8_t digest[MH_DIGEST_BYTES])
{
    return mbedtls_sha256_finish((mbedtls_sha256_context *)ctx, digest) ? -1 : 0;
}

void mh_sha256_free(mh_sha256_ctx *ctx)
{
    mbedtls_sha256_free((mbedtls_sha256_context *)ctx);
}

int mh_sha256(const void *data, size_t bytes, uint8_t digest[MH_DIGEST_BYTES])
{
    mh_sha256_ctx ctx;
    int status = mh_sha256_init(&ctx);
    if (!status)
        status = mh_sha256_update(&ctx, data, bytes);
    if (!status)
        status = mh_sha256_final(&ctx, digest);
    mh_sha256_free(&ctx);
    return status;
}
