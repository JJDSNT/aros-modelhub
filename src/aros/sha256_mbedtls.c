/* Core SHA-256 interface on mbedcrypto from the pair's SDK (ISSUE-0001 D5). */
#include <mbedtls/sha256.h>

#include "../core/core.h"

_Static_assert(sizeof(mbedtls_sha256_context) <= sizeof(pas_sha256_ctx), "context storage");
_Static_assert(_Alignof(mbedtls_sha256_context) <= _Alignof(pas_sha256_ctx), "context alignment");

/* sha256.o needs only this from platform_util.o. Defining it here keeps the
 * rest of platform_util.o (gmtime, mbedtls_free) and with it the C runtime
 * allocator out of the library. */
void mbedtls_platform_zeroize(void *buffer, size_t length)
{
    volatile unsigned char *p = buffer;
    while (length--)
        *p++ = 0;
}

int pas_sha256_init(pas_sha256_ctx *ctx)
{
    mbedtls_sha256_init((mbedtls_sha256_context *)ctx);
    return mbedtls_sha256_starts((mbedtls_sha256_context *)ctx, 0) ? -1 : 0;
}

int pas_sha256_update(pas_sha256_ctx *ctx, const void *data, size_t bytes)
{
    return mbedtls_sha256_update((mbedtls_sha256_context *)ctx, data, bytes) ? -1 : 0;
}

int pas_sha256_final(pas_sha256_ctx *ctx, uint8_t digest[PAS_DIGEST_BYTES])
{
    return mbedtls_sha256_finish((mbedtls_sha256_context *)ctx, digest) ? -1 : 0;
}

void pas_sha256_free(pas_sha256_ctx *ctx)
{
    mbedtls_sha256_free((mbedtls_sha256_context *)ctx);
}

int pas_sha256(const void *data, size_t bytes, uint8_t digest[PAS_DIGEST_BYTES])
{
    pas_sha256_ctx ctx;
    int status = pas_sha256_init(&ctx);
    if (!status)
        status = pas_sha256_update(&ctx, data, bytes);
    if (!status)
        status = pas_sha256_final(&ctx, digest);
    pas_sha256_free(&ctx);
    return status;
}
