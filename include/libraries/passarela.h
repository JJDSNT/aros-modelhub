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
#define PAS_ENGINE 15       /* the execution engine refused the model (pas_inf_load) */
#define PAS_AMBIGUOUS 16    /* more than one catalog matches the reference */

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

/* Physical MODELS: roots. The caller sets size before PasGetModelRoots.
 * A root with a failed lookup has an empty path and its own status.
 * Read-only reports the volume's DOS write-protection flag. */
#define PAS_MODEL_ROOTS_MAX 32
#define PAS_MODEL_ROOT_PATH_BYTES 1025
#define PAS_MODEL_ROOT_READ_ONLY 1

struct PasModelRoot {
    LONG status;
    ULONG flags;
    UBYTE path[PAS_MODEL_ROOT_PATH_BYTES];
};

struct PasModelRoots {
    ULONG size;
    ULONG count;
    struct PasModelRoot roots[PAS_MODEL_ROOTS_MAX];
};

/* PasOpenCatalog tags. */
#define PASA_Root (TAG_USER + 0x50530001) /* CONST_STRPTR, legacy default "PASSARELA:" */
#define PASA_Conventional (TAG_USER + 0x50530002) /* BOOL, SQLite over MODELS: unless a root is supplied */

/* PasResolve flags. */
#define PAS_RESOLVE_VERIFY 1    /* rehash every file; require verified content */
#define PAS_RESOLVE_ANY_STATE 2 /* return a lease whatever the file states;
                                 PasGetLeaseStatus() gives the strict verdict */

/* PasSetAlias flags. */
#define PAS_ALIAS_REPLACE 1

/* Discovery emits candidate paths, not compatibility or integrity evidence.
 * The hook borrows fields for the duration of its call. Returning nonzero
 * stops discovery. */
struct PasDiscoveredFile {
    ULONG size;
    CONST_STRPTR path;
    CONST_STRPTR format;
};

struct PasCatalog;
struct PasLease;
struct PasEnumeration;

#define PAS_PLACEMENTS_MAX 32

struct PasPlacementId {
    UBYTE digest[32];
};

/* Snapshot origin. The physical root pointer is borrowed from the lease. */
struct PasLeaseOrigin {
    ULONG size;
    CONST_STRPTR root;
    struct PasPlacementId placement;
};

struct PasPlacements {
    ULONG size;
    ULONG count;
    struct PasPlacementId ids[PAS_PLACEMENTS_MAX];
};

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


/* Assessment of a file by an execution engine (E2). Passarela does not parse
 * model content: it asks the engine, through an optional adapter that opens
 * inference.library (version 7 or later) only for the call, and persists
 * nothing. The answer is advisory; the engine decides again at load time. */
#define PAS_ASSESS_UNAVAILABLE 0 /* no engine to ask */
#define PAS_ASSESS_SUPPORTED 1
#define PAS_ASSESS_UNSUPPORTED 2
#define PAS_ASSESS_UNKNOWN 3     /* the engine cannot tell before loading, or the
                                    file's format has no engine mapping */

#define PAS_ASSESSED_METADATA 1  /* architecture .. kv_heads are valid */
#define PAS_ASSESSED_ESTIMATE 2  /* context_length .. session_bytes are valid */
#define PAS_ASSESSED_CONDITION 4 /* available_bytes .. verdict are valid */

#define PAS_VERDICT_UNKNOWN 0
#define PAS_VERDICT_FITS 1         /* the estimate fits the memory free when assessed */
#define PAS_VERDICT_INSUFFICIENT 2
#define PAS_VERDICT_BUSY 3         /* the engine holds its maximum of models */

#define PAS_ARCHITECTURE_BYTES 32

struct PasAssessment {
    ULONG size;
    ULONG result;              /* PAS_ASSESS_* */
    CONST_STRPTR reason;       /* short explanation */
    ULONG flags;               /* PAS_ASSESSED_* */
    /* Evidence: who answered, with what, and when. */
    CONST_STRPTR engine;       /* "inference.library"; NULL when unavailable */
    UWORD engine_version, engine_revision;
    CONST_STRPTR backend;      /* engine backend that answered; NULL: none */
    CONST_STRPTR profile;      /* backend build profile; NULL: not reported */
    struct DateStamp time;
    /* Descriptive metadata as the engine read it. */
    char architecture[PAS_ARCHITECTURE_BYTES];
    UQUAD tensor_bytes, vocabulary;
    ULONG layers, embedding, heads, kv_heads;
    /* Resource estimate in system memory: load, its largest contiguous
     * block, and one session at context_length positions (0: in the load). */
    ULONG context_length;
    UQUAD model_bytes, model_contiguous_bytes, session_bytes;
    /* Condition when assessed. */
    UQUAD available_bytes, largest_free_bytes;
    ULONG verdict;             /* PAS_VERDICT_* */
};

#endif
