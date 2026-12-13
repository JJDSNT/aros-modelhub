#ifndef MODELHUB_CORE_H
#define MODELHUB_CORE_H

/* Portable catalog core: canonical text formats, validation and index
 * changes. No AROS or C library dependency beyond <stdint.h>/<stddef.h>;
 * memory comes from the caller's allocator. Built into modelhub.library and
 * into the host unit tests. */

#include <stddef.h>
#include <stdint.h>

/* Status codes: the same values as libraries/modelhub.h. */
#define MH_OK 0
#define MH_INVALID 1
#define MH_NO_MEMORY 2
#define MH_NOT_FOUND 3
#define MH_EXISTS 4
#define MH_MALFORMED 5
#define MH_UNSUPPORTED 6
#define MH_IO 7
#define MH_CANCELED 8
#define MH_LIMIT 9
#define MH_UNAVAILABLE 10
#define MH_MODIFIED 11
#define MH_INTEGRITY 12
#define MH_BUSY 13
#define MH_LARGE_FILE 14   /* the file system does not report this file's 64-bit size */

#define MH_EVIDENCE_UNKNOWN 0
#define MH_EVIDENCE_DECLARED 1
#define MH_EVIDENCE_INFERRED 2

#define MH_INTEGRITY_UNVERIFIED 0
#define MH_INTEGRITY_VERIFIED 1
#define MH_INTEGRITY_MISMATCH 2

/* Format bounds. They bound memory and parsing work; they are not model
 * limits: file sizes are 64-bit and checked. */
#define MH_MANIFEST_MAX_BYTES (64u * 1024)
#define MH_MANIFEST_MAX_FILES 256
#define MH_INDEX_MAX_BYTES (16u * 1024 * 1024)
#define MH_VALUE_MAX 1024
#define MH_TOKEN_MAX 64
#define MH_NAME_MAX 255
#define MH_ALIAS_MAX 128
#define MH_PATH_MAX 1024

#define MH_DIGEST_BYTES 32
#define MH_DIGEST_HEX 64

struct mh_alloc {
    void *(*alloc)(size_t bytes, void *context); /* zeroed memory or NULL */
    void (*free)(void *memory, void *context);
    void *context;
};

/* SHA-256, implemented per platform (mbedcrypto on AROS, OpenSSL on the
 * host test build). */
typedef struct {
    uint64_t opaque[48];
} mh_sha256_ctx;
int mh_sha256_init(mh_sha256_ctx *ctx);
int mh_sha256_update(mh_sha256_ctx *ctx, const void *data, size_t bytes);
int mh_sha256_final(mh_sha256_ctx *ctx, uint8_t digest[MH_DIGEST_BYTES]);
void mh_sha256_free(mh_sha256_ctx *ctx);
int mh_sha256(const void *data, size_t bytes, uint8_t digest[MH_DIGEST_BYTES]);

/* DOS datestamp, kept as plain numbers. */
struct mh_date {
    uint32_t days, minute, tick;
};

/* Text helpers. */
size_t mh_strnlen(const char *text, size_t limit);
void mh_copy(void *to, const void *from, size_t bytes);
int mh_digest_compare(const uint8_t *a, const uint8_t *b);
int mh_alias_compare(const char *a, const char *b); /* ASCII case folding */
void mh_hex_encode(const uint8_t digest[MH_DIGEST_BYTES], char text[MH_DIGEST_HEX + 1]);
int mh_hex_decode(const char *text, size_t length, uint8_t digest[MH_DIGEST_BYTES]);
int mh_is_digest_text(const char *text); /* 64 lowercase hex digits, NUL-terminated */

/* Validation of values stored in the formats. */
int mh_valid_value(const char *text);  /* printable UTF-8, 1..MH_VALUE_MAX, trimmed */
int mh_valid_token(const char *text);  /* [a-z0-9._+-], 1..MH_TOKEN_MAX */
int mh_valid_name(const char *text);   /* safe relative file name */
int mh_valid_alias(const char *text);  /* [A-Za-z0-9._+-], starts alnum, not a digest */
int mh_valid_path(const char *text);   /* printable UTF-8, 1..MH_PATH_MAX */

/* Container magic only: "gguf" or "ort", else NULL. Never parses content. */
const char *mh_infer_format(const uint8_t *head, size_t bytes);

/* Package manifest. Its canonical text is the package identity. */
struct mh_file {
    const char *name, *role, *format; /* format NULL when unknown */
    int format_evidence;
    uint64_t size;
    uint8_t sha256[MH_DIGEST_BYTES];
};

struct mh_manifest {
    const char *modality, *license, *provenance; /* NULL when absent */
    unsigned file_count;
    struct mh_file *files;
};

int mh_manifest_validate(const struct mh_manifest *manifest);
/* Writes the canonical text into buffer when capacity allows; returns the
 * length needed, 0 for an invalid manifest. */
size_t mh_manifest_write(const struct mh_manifest *manifest, char *buffer, size_t capacity);
/* Parses in place (buffer is modified; strings point into it). files must
 * hold MH_MANIFEST_MAX_FILES entries. */
int mh_manifest_parse(char *buffer, size_t length, struct mh_manifest *manifest,
                      struct mh_file *files);

/* Catalog index: one generation of the mutable records. All arrays are
 * sorted (digests by bytes, aliases case-insensitively) and unique. */
struct mh_package_rec {
    uint8_t id[MH_DIGEST_BYTES];
    const char *source; /* source kind token */
    struct mh_date registered;
};

struct mh_alias_rec {
    const char *name;
    uint8_t package[MH_DIGEST_BYTES];
};

struct mh_location_rec {
    uint8_t artifact[MH_DIGEST_BYTES];
    uint64_t size;
    struct mh_date date;       /* DOS datestamp recorded for the quick check */
    int integrity;             /* last verification result */
    struct mh_date verified;   /* time of that result */
    const char *path;
};

struct mh_index {
    uint64_t generation;
    unsigned package_count, alias_count, location_count;
    struct mh_package_rec *packages;
    struct mh_alias_rec *aliases;
    struct mh_location_rec *locations;
    void *block; /* owned allocation, released by mh_index_free */
};

void mh_index_init(struct mh_index *index);
void mh_index_free(struct mh_index *index, const struct mh_alloc *allocator);
int mh_index_parse(char *buffer, size_t length, const struct mh_alloc *allocator,
                   struct mh_index *index);
/* Canonical text with a trailing SHA-256 checksum line; returns the length
 * needed, 0 for an invalid index. */
size_t mh_index_write(const struct mh_index *index, char *buffer, size_t capacity);

int mh_index_find_package(const struct mh_index *index, const uint8_t *id);
int mh_index_find_alias(const struct mh_index *index, const char *name);
int mh_index_find_location(const struct mh_index *index, const uint8_t *artifact);

/* One change to an index; produces a new index for the next generation.
 * Strings are not copied: keep them alive until the new index is written. */
#define MH_CHANGE_REPLACE_ALIAS 1
struct mh_change {
    const struct mh_package_rec *package;     /* added when absent */
    const char *alias;                        /* set to alias_package when not NULL */
    const uint8_t *alias_package;
    unsigned flags;
    unsigned location_count;                  /* replaced or added */
    const struct mh_location_rec *locations;
};
int mh_index_apply(const struct mh_index *base, const struct mh_change *change,
                   const struct mh_alloc *allocator, struct mh_index *result);

#endif
