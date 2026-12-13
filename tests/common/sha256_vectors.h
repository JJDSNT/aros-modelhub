#ifndef PASSARELA_SHA256_VECTORS_H
#define PASSARELA_SHA256_VECTORS_H

/* FIPS 180-4 / NIST CAVP SHA-256 vectors, checked through the pas_sha256
 * interface on every platform implementation. Returns the number of
 * failures. */
#include "../../src/core/core.h"

static int pas_check_sha256_vectors(void)
{
    static const struct {
        const char *message;
        const char *digest;
    } vectors[] = {
        {"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
         "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
    };
    int failures = 0;
    uint8_t digest[PAS_DIGEST_BYTES];
    char text[PAS_DIGEST_HEX + 1];
    for (unsigned i = 0; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
        if (pas_sha256(vectors[i].message, pas_strnlen(vectors[i].message, 1024), digest) != 0)
            ++failures;
        pas_hex_encode(digest, text);
        for (unsigned j = 0; j < PAS_DIGEST_HEX; ++j)
            if (text[j] != vectors[i].digest[j]) {
                ++failures;
                break;
            }
    }
    /* One million 'a' in uneven chunks, through the streaming interface. */
    static char chunk[1000];
    for (unsigned j = 0; j < sizeof(chunk); ++j)
        chunk[j] = 'a';
    pas_sha256_ctx ctx;
    unsigned long total = 0, step = 1;
    if (pas_sha256_init(&ctx) != 0)
        return failures + 1;
    while (total < 1000000ul) {
        unsigned long n = step;
        if (n > 1000000ul - total)
            n = 1000000ul - total;
        if (pas_sha256_update(&ctx, chunk, n) != 0)
            ++failures;
        total += n;
        step = step % 997 + 3;
    }
    if (pas_sha256_final(&ctx, digest) != 0)
        ++failures;
    pas_sha256_free(&ctx);
    pas_hex_encode(digest, text);
    const char *million = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";
    for (unsigned j = 0; j < PAS_DIGEST_HEX; ++j)
        if (text[j] != million[j]) {
            ++failures;
            break;
        }
    return failures;
}

#endif
