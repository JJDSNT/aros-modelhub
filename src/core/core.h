#ifndef PASSARELA_CORE_H
#define PASSARELA_CORE_H

/* Portable catalog core: canonical text formats, validation and index
 * changes. No AROS or C library dependency beyond <stdint.h>/<stddef.h>;
 * memory comes from the caller's allocator. Built into passarela.library and
 * into the host unit tests. */

#include <stddef.h>
#include <stdint.h>

/* Status codes: the same values as libraries/passarela.h. */
#define PAS_OK 0
#define PAS_INVALID 1
#define PAS_NO_MEMORY 2
#define PAS_NOT_FOUND 3
#define PAS_EXISTS 4
#define PAS_MALFORMED 5
#define PAS_UNSUPPORTED 6
#define PAS_IO 7
#define PAS_CANCELED 8
#define PAS_LIMIT 9
#define PAS_UNAVAILABLE 10
#define PAS_MODIFIED 11
#define PAS_INTEGRITY 12
#define PAS_BUSY 13
#define PAS_LARGE_FILE 14   /* the file system does not report this file's 64-bit size */

#define PAS_EVIDENCE_UNKNOWN 0
#define PAS_EVIDENCE_DECLARED 1
#define PAS_EVIDENCE_INFERRED 2

#define PAS_INTEGRITY_UNVERIFIED 0
#define PAS_INTEGRITY_VERIFIED 1
#define PAS_INTEGRITY_MISMATCH 2

/* Format bounds. They bound memory and parsing work; they are not model
 * limits: file sizes are 64-bit and checked. */
#define PAS_MANIFEST_MAX_BYTES (64u * 1024)
#define PAS_MANIFEST_MAX_FILES 256
#define PAS_INDEX_MAX_BYTES (16u * 1024 * 1024)
#define PAS_VALUE_MAX 1024
#define PAS_TOKEN_MAX 64
#define PAS_NAME_MAX 255
#define PAS_ALIAS_MAX 128
#define PAS_PATH_MAX 1024

#define PAS_DIGEST_BYTES 32
#define PAS_DIGEST_HEX 64

struct pas_alloc {
    void *(*alloc)(size_t bytes, void *context); /* zeroed memory or NULL */
    void (*free)(void *memory, void *context);
    void *context;
};

/* SHA-256, implemented per platform (mbedcrypto on AROS, OpenSSL on the
 * host test build). */
typedef struct {
    uint64_t opaque[48];
} pas_sha256_ctx;
int pas_sha256_init(pas_sha256_ctx *ctx);
int pas_sha256_update(pas_sha256_ctx *ctx, const void *data, size_t bytes);
int pas_sha256_final(pas_sha256_ctx *ctx, uint8_t digest[PAS_DIGEST_BYTES]);
void pas_sha256_free(pas_sha256_ctx *ctx);
int pas_sha256(const void *data, size_t bytes, uint8_t digest[PAS_DIGEST_BYTES]);

/* DOS datestamp, kept as plain numbers. */
struct pas_date {
    uint32_t days, minute, tick;
};

/* Text helpers. */
size_t pas_strnlen(const char *text, size_t limit);
void pas_copy(void *to, const void *from, size_t bytes);
int pas_digest_compare(const uint8_t *a, const uint8_t *b);
int pas_alias_compare(const char *a, const char *b); /* ASCII case folding */
void pas_hex_encode(const uint8_t digest[PAS_DIGEST_BYTES], char text[PAS_DIGEST_HEX + 1]);
int pas_hex_decode(const char *text, size_t length, uint8_t digest[PAS_DIGEST_BYTES]);
int pas_is_digest_text(const char *text); /* 64 lowercase hex digits, NUL-terminated */

/* Validation of values stored in the formats. */
int pas_valid_value(const char *text);  /* printable UTF-8, 1..PAS_VALUE_MAX, trimmed */
int pas_valid_token(const char *text);  /* [a-z0-9._+-], 1..PAS_TOKEN_MAX */
int pas_valid_name(const char *text);   /* safe relative file name */
int pas_valid_alias(const char *text);  /* [A-Za-z0-9._+-], starts alnum, not a digest */
int pas_valid_path(const char *text);   /* printable UTF-8, 1..PAS_PATH_MAX */

/* Container magic only: "gguf" or "ort", else NULL. Never parses content. */
const char *pas_infer_format(const uint8_t *head, size_t bytes);

/* Package manifest. Its canonical text is the package identity. */
struct pas_file {
    const char *name, *role, *format; /* format NULL when unknown */
    int format_evidence;
    uint64_t size;
    uint8_t sha256[PAS_DIGEST_BYTES];
};

struct pas_manifest {
    const char *modality, *license, *provenance; /* NULL when absent */
    unsigned file_count;
    struct pas_file *files;
};

int pas_manifest_validate(const struct pas_manifest *manifest);
/* Writes the canonical text into buffer when capacity allows; returns the
 * length needed, 0 for an invalid manifest. */
size_t pas_manifest_write(const struct pas_manifest *manifest, char *buffer, size_t capacity);
/* Parses in place (buffer is modified; strings point into it). files must
 * hold PAS_MANIFEST_MAX_FILES entries. */
int pas_manifest_parse(char *buffer, size_t length, struct pas_manifest *manifest,
                      struct pas_file *files);

/* Catalog index: one generation of the mutable records. All arrays are
 * sorted (digests by bytes, aliases case-insensitively) and unique. */
struct pas_package_rec {
    uint8_t id[PAS_DIGEST_BYTES];
    const char *source; /* source kind token */
    struct pas_date registered;
};

struct pas_alias_rec {
    const char *name;
    uint8_t package[PAS_DIGEST_BYTES];
};

struct pas_location_rec {
    uint8_t artifact[PAS_DIGEST_BYTES];
    uint64_t size;
    struct pas_date date;       /* DOS datestamp recorded for the quick check */
    int integrity;             /* last verification result */
    struct pas_date verified;   /* time of that result */
    const char *path;
};

struct pas_index {
    uint64_t generation;
    unsigned package_count, alias_count, location_count;
    struct pas_package_rec *packages;
    struct pas_alias_rec *aliases;
    struct pas_location_rec *locations;
    void *block; /* owned allocation, released by pas_index_free */
};

void pas_index_init(struct pas_index *index);
void pas_index_free(struct pas_index *index, const struct pas_alloc *allocator);
int pas_index_parse(char *buffer, size_t length, const struct pas_alloc *allocator,
                   struct pas_index *index);
/* Canonical text with a trailing SHA-256 checksum line; returns the length
 * needed, 0 for an invalid index. */
size_t pas_index_write(const struct pas_index *index, char *buffer, size_t capacity);

int pas_index_find_package(const struct pas_index *index, const uint8_t *id);
int pas_index_find_alias(const struct pas_index *index, const char *name);
int pas_index_find_location(const struct pas_index *index, const uint8_t *artifact);

/* One change to an index; produces a new index for the next generation.
 * Strings are not copied: keep them alive until the new index is written. */
#define PAS_CHANGE_REPLACE_ALIAS 1
struct pas_change {
    const struct pas_package_rec *package;     /* added when absent */
    const char *alias;                        /* set to alias_package when not NULL */
    const uint8_t *alias_package;
    unsigned flags;
    unsigned location_count;                  /* replaced or added */
    const struct pas_location_rec *locations;
};
int pas_index_apply(const struct pas_index *base, const struct pas_change *change,
                   const struct pas_alloc *allocator, struct pas_index *result);

#endif
