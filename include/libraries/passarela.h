#ifndef LIBRARIES_PASSARELA_H
#define LIBRARIES_PASSARELA_H

/* passarela.library: catalog of local model packages (ISSUE-0001, E1).
 * Experimental interface, version 0.x: no ABI stability before evidence.
 * Structures that the library fills carry their own size; set it to
 * sizeof the structure before the call. */

#include <exec/types.h>
#include <dos/dos.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>

#define PASSARELA_NAME "passarela.library"

/* Status codes. */
#define PAS_OK 0
#define PAS_INVALID 1       /* bad argument */
#define PAS_NO_MEMORY 2
#define PAS_NOT_FOUND 3     /* no such alias or package */
#define PAS_EXISTS 4        /* alias already names another package */
#define PAS_MALFORMED 5     /* catalog data failed validation */
#define PAS_UNSUPPORTED 6   /* unknown catalog format version */
#define PAS_IO 7            /* DOS error; see IoErr() */
#define PAS_CANCELED 8
#define PAS_LIMIT 9         /* a bound of the catalog format was exceeded */
#define PAS_UNAVAILABLE 10  /* catalog root, file or volume not available */
#define PAS_MODIFIED 11     /* quick check: file metadata changed */
#define PAS_INTEGRITY 12    /* verification: content does not match its digest */
#define PAS_BUSY 13
#define PAS_LARGE_FILE 14   /* the file system does not report this file's 64-bit size */

/* Evidence level of a metadata value. */
#define PAS_EVIDENCE_UNKNOWN 0
#define PAS_EVIDENCE_DECLARED 1
#define PAS_EVIDENCE_INFERRED 2

/* Quick check of a file: availability and change of its metadata (size and
 * DOS datestamp) against the registration record. Never a statement of
 * content integrity. */
#define PAS_AVAIL_UNCHECKED 0
#define PAS_AVAIL_UNCHANGED 1
#define PAS_AVAIL_MODIFIED 2
#define PAS_AVAIL_MISSING 3
#define PAS_AVAIL_OFFLINE 4

/* Cryptographic integrity: content rehashed and compared with its SHA-256. */
#define PAS_INTEGRITY_UNVERIFIED 0
#define PAS_INTEGRITY_VERIFIED 1
#define PAS_INTEGRITY_MISMATCH 2

/* PasOpenCatalog tags. */
#define PASA_Root (TAG_USER + 0x50530001) /* CONST_STRPTR, default "PASSARELA:" */

/* PasResolve flags. */
#define PAS_RESOLVE_VERIFY 1    /* rehash every file; require verified content */
#define PAS_RESOLVE_ANY_STATE 2 /* return a lease whatever the file states;
                                 PasGetLeaseStatus() gives the strict verdict */

/* PasSetAlias flags. */
#define PAS_ALIAS_REPLACE 1

struct PasCatalog;
struct PasLease;
struct PasEnumeration;

struct PasPackageId {
    UBYTE digest[32]; /* SHA-256 of the canonical package manifest */
};

/* One file of a package to register. */
struct PasFileSpec {
    ULONG size;           /* sizeof(struct PasFileSpec) */
    CONST_STRPTR path;    /* existing file */
    CONST_STRPTR name;    /* name in the package; NULL: the file part of path */
    CONST_STRPTR role;    /* weights, tokenizer, config, vocabulary, other... */
    CONST_STRPTR format;  /* NULL: inferred from container magic or unknown */
};

struct PasPackageSpec {
    ULONG size;               /* sizeof(struct PasPackageSpec) */
    CONST_STRPTR alias;       /* name given to the package */
    CONST_STRPTR modality;    /* NULL: unknown */
    CONST_STRPTR license;     /* NULL: unknown */
    CONST_STRPTR provenance;  /* NULL: none */
    ULONG file_count;
    const struct PasFileSpec *files;
};

/* Passed as the message of the progress hook while files are hashed. A
 * nonzero hook result cancels the operation. */
struct PasProgress {
    ULONG size;
    ULONG file_index, file_count;
    UQUAD done, total; /* bytes of the current file */
};

struct PasEntry {
    ULONG size;
    struct PasPackageId id;
    CONST_STRPTR alias; /* NULL for a package that no alias names */
};

struct PasPackageInfo {
    ULONG size;
    struct PasPackageId id;
    CONST_STRPTR alias;      /* name the lease was resolved by; NULL for an id */
    CONST_STRPTR modality;
    ULONG modality_evidence;
    CONST_STRPTR license;
    ULONG license_evidence;
    CONST_STRPTR provenance; /* NULL: none */
    CONST_STRPTR source;     /* source kind, "local-reference" */
    struct DateStamp registered;
    ULONG file_count;
    UQUAD total_bytes;
};

struct PasFileInfo {
    ULONG size;
    CONST_STRPTR name, role, format;
    ULONG format_evidence;
    UQUAD bytes;
    UBYTE sha256[32];
    CONST_STRPTR path;        /* location; NULL when none is recorded */
    ULONG availability;       /* PAS_AVAIL_*, quick check of this resolve */
    ULONG integrity;          /* PAS_INTEGRITY_*, of this resolve */
    ULONG last_integrity;     /* last recorded verification result */
    struct DateStamp last_verified; /* zero when never verified */
};

#endif
