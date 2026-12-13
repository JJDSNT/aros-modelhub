#ifndef LIBRARIES_MODELHUB_H
#define LIBRARIES_MODELHUB_H

/* modelhub.library: catalog of local model packages (ISSUE-0001, E1).
 * Experimental interface, version 0.x: no ABI stability before evidence.
 * Structures that the library fills carry their own size; set it to
 * sizeof the structure before the call. */

#include <exec/types.h>
#include <dos/dos.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>

#define MODELHUB_NAME "modelhub.library"

/* Status codes. */
#define MH_OK 0
#define MH_INVALID 1       /* bad argument */
#define MH_NO_MEMORY 2
#define MH_NOT_FOUND 3     /* no such alias or package */
#define MH_EXISTS 4        /* alias already names another package */
#define MH_MALFORMED 5     /* catalog data failed validation */
#define MH_UNSUPPORTED 6   /* unknown catalog format version */
#define MH_IO 7            /* DOS error; see IoErr() */
#define MH_CANCELED 8
#define MH_LIMIT 9         /* a bound of the catalog format was exceeded */
#define MH_UNAVAILABLE 10  /* catalog root, file or volume not available */
#define MH_MODIFIED 11     /* quick check: file metadata changed */
#define MH_INTEGRITY 12    /* verification: content does not match its digest */
#define MH_BUSY 13
#define MH_LARGE_FILE 14   /* the file system does not report this file's 64-bit size */

/* Evidence level of a metadata value. */
#define MH_EVIDENCE_UNKNOWN 0
#define MH_EVIDENCE_DECLARED 1
#define MH_EVIDENCE_INFERRED 2

/* Quick check of a file: availability and change of its metadata (size and
 * DOS datestamp) against the registration record. Never a statement of
 * content integrity. */
#define MH_AVAIL_UNCHECKED 0
#define MH_AVAIL_UNCHANGED 1
#define MH_AVAIL_MODIFIED 2
#define MH_AVAIL_MISSING 3
#define MH_AVAIL_OFFLINE 4

/* Cryptographic integrity: content rehashed and compared with its SHA-256. */
#define MH_INTEGRITY_UNVERIFIED 0
#define MH_INTEGRITY_VERIFIED 1
#define MH_INTEGRITY_MISMATCH 2

/* MhOpenCatalog tags. */
#define MHA_Root (TAG_USER + 0x4d480001) /* CONST_STRPTR, default "MODELHUB:" */

/* MhResolve flags. */
#define MH_RESOLVE_VERIFY 1    /* rehash every file; require verified content */
#define MH_RESOLVE_ANY_STATE 2 /* return a lease whatever the file states;
                                 MhGetLeaseStatus() gives the strict verdict */

/* MhSetAlias flags. */
#define MH_ALIAS_REPLACE 1

struct MhCatalog;
struct MhLease;
struct MhEnumeration;

struct MhPackageId {
    UBYTE digest[32]; /* SHA-256 of the canonical package manifest */
};

/* One file of a package to register. */
struct MhFileSpec {
    ULONG size;           /* sizeof(struct MhFileSpec) */
    CONST_STRPTR path;    /* existing file */
    CONST_STRPTR name;    /* name in the package; NULL: the file part of path */
    CONST_STRPTR role;    /* weights, tokenizer, config, vocabulary, other... */
    CONST_STRPTR format;  /* NULL: inferred from container magic or unknown */
};

struct MhPackageSpec {
    ULONG size;               /* sizeof(struct MhPackageSpec) */
    CONST_STRPTR alias;       /* name given to the package */
    CONST_STRPTR modality;    /* NULL: unknown */
    CONST_STRPTR license;     /* NULL: unknown */
    CONST_STRPTR provenance;  /* NULL: none */
    ULONG file_count;
    const struct MhFileSpec *files;
};

/* Passed as the message of the progress hook while files are hashed. A
 * nonzero hook result cancels the operation. */
struct MhProgress {
    ULONG size;
    ULONG file_index, file_count;
    UQUAD done, total; /* bytes of the current file */
};

struct MhEntry {
    ULONG size;
    struct MhPackageId id;
    CONST_STRPTR alias; /* NULL for a package that no alias names */
};

struct MhPackageInfo {
    ULONG size;
    struct MhPackageId id;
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

struct MhFileInfo {
    ULONG size;
    CONST_STRPTR name, role, format;
    ULONG format_evidence;
    UQUAD bytes;
    UBYTE sha256[32];
    CONST_STRPTR path;        /* location; NULL when none is recorded */
    ULONG availability;       /* MH_AVAIL_*, quick check of this resolve */
    ULONG integrity;          /* MH_INTEGRITY_*, of this resolve */
    ULONG last_integrity;     /* last recorded verification result */
    struct DateStamp last_verified; /* zero when never verified */
};

#endif
