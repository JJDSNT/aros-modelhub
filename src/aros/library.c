/* passarela.library (ISSUE-0001 E1): catalog of local model packages.
 *
 * Disk layout under the catalog root (PASSARELA: by default):
 *   Catalog/Packages/<package id>.manifest   immutable, content-addressed
 *   Catalog/Index.<generation>               mutable records, checksummed
 *
 * One library-wide semaphore orders catalog access: shared for reads,
 * exclusive for writes. It is never held while files are hashed. Leases are
 * in-memory snapshots and keep the library from being expunged. */

#include <aros/symbolsets.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <proto/dos.h>
#include <proto/dos64.h>
#include <proto/exec.h>
#include <proto/utility.h>
#include <utility/hooks.h>

#include <libraries/passarela.h>

#include "../core/core.h"
#include "engine.h"

#ifdef PAS_CONVENTIONAL_SQLITE
#include "../core/sqlite_catalog.h"
#include "storage_barrier.h"
int pas_sqlite_vfs(sqlite3_vfs *vfs);
static LONG get_model_roots(struct PasModelRoots *result);
#endif

#define CATALOG_MAGIC 0x50534341 /* PSCA */
#define LEASE_MAGIC 0x50534c45   /* PSLE */
#define ENUM_MAGIC 0x5053454e    /* PSEN */
#define CHUNK (64 * 1024)
#define PATH_BYTES (PAS_PATH_MAX + 1)
#define INDEX_CANDIDATES 8

static const char source_kind[] = "local-reference";

struct PasCatalog {
    ULONG magic;
    char root[PATH_BYTES];
    BOOL conventional;
};

struct LeaseFile {
    STRPTR name, role, format, path;
    ULONG format_evidence;
    UQUAD bytes;
    UBYTE sha256[PAS_DIGEST_BYTES];
    ULONG availability, integrity, last_integrity;
    struct DateStamp last_verified;
    struct pas_date recorded; /* datestamp recorded for the quick check */
    UQUAD recorded_size;
};

struct PasLease {
    ULONG magic;
    struct PasLease *active_next;
    struct PasPackageId id;
#ifdef PAS_CONVENTIONAL_SQLITE
    uint8_t placement[PAS_DIGEST_BYTES];
    char catalog_root[PATH_BYTES];
#endif
    STRPTR alias, modality, license, provenance, source;
    ULONG modality_evidence, license_evidence;
    struct DateStamp registered;
    ULONG file_count;
    UQUAD total;
    ULONG flags; /* PasResolve flags this lease was resolved with */
    struct LeaseFile *files;
    char *strings, *strings_end;
};

struct EnumEntry {
    struct PasPackageId id;
    STRPTR alias;
};

struct PasEnumeration {
    ULONG magic;
    ULONG count;
    struct EnumEntry *entries;
};

static struct SignalSemaphore catalog_lock;
static struct PasLease *active_leases;
static ULONG live_objects; /* catalogs, leases and enumerations */

static int init_library(LIBBASETYPEPTR base)
{
    (void)base;
    InitSemaphore(&catalog_lock);
    return 1;
}

/* Refuse expunge while any lease, catalog or enumeration is alive. */
static int expunge_library(LIBBASETYPEPTR base)
{
    (void)base;
    return live_objects == 0;
}

ADD2INITLIB(init_library, 0);
ADD2EXPUNGELIB(expunge_library, 0);

static void count_object(int delta)
{
    Forbid();
    live_objects += delta;
    Permit();
}

static void track_lease(struct PasLease *lease)
{
    Forbid();
    lease->active_next = active_leases;
    active_leases = lease;
    Permit();
}

static void free_lease_snapshot(struct PasLease *lease)
{
    if (!lease)
        return;
    Forbid();
    struct PasLease **next = &active_leases;
    while (*next && *next != lease)
        next = &(*next)->active_next;
    if (*next)
        *next = lease->active_next;
    Permit();
    FreeVec(lease);
}

/* ---- small helpers ---------------------------------------------------- */

static void *core_alloc(size_t bytes, void *context)
{
    (void)context;
    return bytes ? AllocVec(bytes, MEMF_ANY | MEMF_CLEAR) : NULL;
}

static void core_free(void *memory, void *context)
{
    (void)context;
    FreeVec(memory);
}

static const struct pas_alloc allocator = {core_alloc, core_free, NULL};

static size_t text_length(const char *text)
{
    return pas_strnlen(text, (size_t)-1);
}

static int is_process(void)
{
    return FindTask(NULL)->tc_Node.ln_Type == NT_PROCESS;
}

/* No "insert volume" requesters: an absent volume is a reported state. */
static APTR quiet_begin(void)
{
    struct Process *self = (struct Process *)FindTask(NULL);
    APTR previous = self->pr_WindowPtr;
    self->pr_WindowPtr = (APTR)-1;
    return previous;
}

static void quiet_end(APTR previous)
{
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = previous;
}

static void to_date(const struct DateStamp *d, struct pas_date *out)
{
    out->days = (uint32_t)d->ds_Days;
    out->minute = (uint32_t)d->ds_Minute;
    out->tick = (uint32_t)d->ds_Tick;
}

static void from_date(const struct pas_date *d, struct DateStamp *out)
{
    out->ds_Days = d->days;
    out->ds_Minute = d->minute;
    out->ds_Tick = d->tick;
}

static int same_date(const struct pas_date *a, const struct pas_date *b)
{
    return a->days == b->days && a->minute == b->minute && a->tick == b->tick;
}

static void now(struct pas_date *out)
{
    struct DateStamp stamp;
    DateStamp(&stamp);
    to_date(&stamp, out);
}

static LONG join(char *buffer, const char *root, const char *a, const char *b)
{
    buffer[0] = 0;
    if (!AddPart((STRPTR)buffer, (CONST_STRPTR)root, PATH_BYTES) ||
        (a && !AddPart((STRPTR)buffer, (CONST_STRPTR)a, PATH_BYTES)) ||
        (b && !AddPart((STRPTR)buffer, (CONST_STRPTR)b, PATH_BYTES)))
        return PAS_LIMIT;
    return PAS_OK;
}

/* True when the volume, device or assign that path names is not mounted.
 * AROS reports a missing volume and a missing file with the same error, so
 * the DOS list decides. */
static int volume_absent(const char *path)
{
    char name[128];
    size_t n = 0;
    while (path[n] && path[n] != ':') {
        if (n + 1 >= sizeof(name))
            return 0;
        name[n] = path[n];
        ++n;
    }
    if (path[n] != ':' || !n)
        return 0; /* relative path: not a volume question */
    name[n] = 0;
    struct DosList *list = LockDosList(LDF_ALL | LDF_READ);
    struct DosList *entry = FindDosEntry(list, (CONST_STRPTR)name, LDF_ALL);
    const int absent = !entry || (entry->dol_Type == DLT_VOLUME && !entry->dol_Task);
    UnLockDosList(LDF_ALL | LDF_READ);
    return absent;
}

static ULONG unavailable_kind(LONG error, const char *path)
{
    switch (error) {
    case ERROR_DEVICE_NOT_MOUNTED:
    case ERROR_NO_DISK:
    case ERROR_NOT_A_DOS_DISK:
        return PAS_AVAIL_OFFLINE;
    default:
        return volume_absent(path) ? PAS_AVAIL_OFFLINE : PAS_AVAIL_MISSING;
    }
}

/* Reads a whole file of at most limit bytes into a NUL-terminated buffer. */
static LONG read_file(const char *path, ULONG limit, char **text, ULONG *length)
{
    *text = NULL;
    *length = 0;
    BPTR file = Open((CONST_STRPTR)path, MODE_OLDFILE);
    if (!file)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? PAS_NOT_FOUND : PAS_IO;
    LONG status = PAS_OK;
    const QUAD size = GetFileSize64(file);
    if (size < 0)
        status = PAS_IO;
    else if ((UQUAD)size > limit)
        status = PAS_LIMIT;
    char *buffer = status == PAS_OK ? AllocVec((ULONG)size + 1, MEMF_ANY) : NULL;
    if (status == PAS_OK && !buffer)
        status = PAS_NO_MEMORY;
    ULONG done = 0;
    while (status == PAS_OK && done < (ULONG)size) {
        const LONG got = Read(file, buffer + done, (ULONG)size - done);
        if (got <= 0)
            status = PAS_IO;
        else
            done += (ULONG)got;
    }
    Close(file);
    if (status != PAS_OK) {
        FreeVec(buffer);
        return status;
    }
    buffer[done] = 0;
    *text = buffer;
    *length = done;
    return PAS_OK;
}

static LONG write_file(const char *path, const char *text, ULONG length)
{
    BPTR file = Open((CONST_STRPTR)path, MODE_NEWFILE);
    if (!file)
        return PAS_IO;
    ULONG done = 0;
    while (done < length) {
        const LONG wrote = Write(file, (APTR)(text + done), length - done);
        if (wrote <= 0)
            break;
        done += (ULONG)wrote;
    }
    const BOOL closed = Close(file);
    if (done != length || !closed) {
        DeleteFile((CONST_STRPTR)path);
        return PAS_IO;
    }
    return PAS_OK;
}

static LONG make_directories(const struct PasCatalog *catalog)
{
    char path[PATH_BYTES];
    const char *parts[] = {"Catalog", "Packages"};
    for (int depth = 1; depth <= 2; ++depth) {
        if (join(path, catalog->root, parts[0], depth == 2 ? parts[1] : NULL) != PAS_OK)
            return PAS_LIMIT;
        BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
        if (!lock)
            lock = CreateDir((CONST_STRPTR)path);
        if (!lock)
            return PAS_IO;
        UnLock(lock);
    }
    return PAS_OK;
}

/* ---- index generations ------------------------------------------------- */

struct LoadedIndex {
    struct pas_index index;
    char *text;               /* index strings point into it */
    UQUAD highest_seen;       /* highest generation number present, valid or not */
};

static void free_loaded(struct LoadedIndex *loaded)
{
    pas_index_free(&loaded->index, &allocator);
    FreeVec(loaded->text);
    loaded->text = NULL;
}

static int index_number(const char *name, UQUAD *number)
{
    static const char prefix[] = "Index.";
    for (unsigned i = 0; i < sizeof(prefix) - 1; ++i)
        if (name[i] != prefix[i])
            return 0;
    uint64_t value = 0;
    const char *digits = name + sizeof(prefix) - 1;
    if (!*digits || (digits[0] == '0'))
        return 0;
    for (; *digits; ++digits) {
        const unsigned d = (unsigned)(*digits - '0');
        if (d > 9 || value > (UINT64_MAX - d) / 10)
            return 0;
        value = value * 10 + d;
    }
    *number = value;
    return 1;
}

/* Lists the highest index generations present, in descending order. */
static LONG list_generations(const struct PasCatalog *catalog, UQUAD *numbers, ULONG *count,
                             UQUAD *highest)
{
    char path[PATH_BYTES];
    *count = 0;
    *highest = 0;
    if (join(path, catalog->root, "Catalog", NULL) != PAS_OK)
        return PAS_LIMIT;
    BPTR dir = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!dir)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? PAS_OK : PAS_UNAVAILABLE;
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (!fib) {
        UnLock(dir);
        return PAS_NO_MEMORY;
    }
    if (Examine(dir, fib)) {
        while (ExNext(dir, fib)) {
            UQUAD number;
            if (fib->fib_DirEntryType >= 0 || !index_number((const char *)fib->fib_FileName, &number))
                continue;
            if (number > *highest)
                *highest = number;
            ULONG at = *count;
            while (at && numbers[at - 1] < number)
                --at;
            if (at >= INDEX_CANDIDATES)
                continue;
            for (ULONG i = (*count < INDEX_CANDIDATES ? *count : INDEX_CANDIDATES - 1); i > at; --i)
                numbers[i] = numbers[i - 1];
            numbers[at] = number;
            if (*count < INDEX_CANDIDATES)
                ++*count;
        }
    }
    const LONG error = IoErr();
    FreeDosObject(DOS_FIB, fib);
    UnLock(dir);
    return error == ERROR_NO_MORE_ENTRIES ? PAS_OK : PAS_IO;
}

static void generation_name(char *name, UQUAD generation)
{
    char digits[24];
    int n = 0;
    do {
        digits[n++] = (char)('0' + generation % 10);
        generation /= 10;
    } while (generation);
    const char prefix[] = "Index.";
    int at = 0;
    for (; prefix[at]; ++at)
        name[at] = prefix[at];
    while (n)
        name[at++] = digits[--n];
    name[at] = 0;
}

/* Loads the newest valid generation. A corrupted newer generation falls back
 * to an older one; an unsupported version never does, so data written by a
 * newer format is not overwritten. No generation at all is an empty
 * catalog. */
static LONG load_index(const struct PasCatalog *catalog, struct LoadedIndex *loaded)
{
    UQUAD numbers[INDEX_CANDIDATES];
    ULONG count;
    pas_index_init(&loaded->index);
    loaded->text = NULL;
    LONG status = list_generations(catalog, numbers, &count, &loaded->highest_seen);
    if (status != PAS_OK)
        return status;
    if (!count)
        return PAS_OK;
    status = PAS_MALFORMED;
    for (ULONG i = 0; i < count; ++i) {
        char name[32], path[PATH_BYTES];
        generation_name(name, numbers[i]);
        if (join(path, catalog->root, "Catalog", name) != PAS_OK)
            return PAS_LIMIT;
        char *text;
        ULONG length;
        status = read_file(path, PAS_INDEX_MAX_BYTES, &text, &length);
        if (status == PAS_OK)
            status = pas_index_parse(text, length, &allocator, &loaded->index);
        if (status == PAS_OK && loaded->index.generation != numbers[i]) {
            pas_index_free(&loaded->index, &allocator);
            status = PAS_MALFORMED;
        }
        if (status == PAS_OK) {
            loaded->text = text;
            return PAS_OK;
        }
        FreeVec(text);
        if (status != PAS_MALFORMED && status != PAS_LIMIT && status != PAS_NOT_FOUND)
            return status;
    }
    return PAS_MALFORMED;
}

/* Writes index as a new generation, reads it back, then removes the
 * generations other than it and keep. */
static LONG store_index(const struct PasCatalog *catalog, struct pas_index *index,
                        UQUAD highest_seen, UQUAD keep)
{
    if (index->generation <= highest_seen) {
        if (highest_seen == UINT64_MAX)
            return PAS_LIMIT;
        index->generation = highest_seen + 1;
    }
    const size_t length = pas_index_write(index, NULL, 0);
    if (!length)
        return PAS_INVALID;
    if (length > PAS_INDEX_MAX_BYTES)
        return PAS_LIMIT;
    char *text = AllocVec(length, MEMF_ANY);
    if (!text)
        return PAS_NO_MEMORY;
    pas_index_write(index, text, length);
    char name[32], path[PATH_BYTES];
    generation_name(name, index->generation);
    LONG status = make_directories(catalog);
    if (status == PAS_OK)
        status = join(path, catalog->root, "Catalog", name);
    if (status == PAS_OK)
        status = write_file(path, text, (ULONG)length);
    if (status == PAS_OK) {
        char *back;
        ULONG back_length;
        status = read_file(path, PAS_INDEX_MAX_BYTES, &back, &back_length);
        if (status == PAS_OK) {
            ULONG i = 0;
            if (back_length != length)
                status = PAS_IO;
            while (status == PAS_OK && i < back_length && back[i] == text[i])
                ++i;
            if (status == PAS_OK && i != back_length)
                status = PAS_IO;
            FreeVec(back);
        }
        if (status != PAS_OK)
            DeleteFile((CONST_STRPTR)path);
    }
    FreeVec(text);
    if (status != PAS_OK)
        return status;

    /* Remove other generations: older ones, and invalid leftovers. */
    UQUAD numbers[INDEX_CANDIDATES], highest;
    ULONG count;
    if (list_generations(catalog, numbers, &count, &highest) == PAS_OK)
        for (ULONG i = 0; i < count; ++i)
            if (numbers[i] != index->generation && numbers[i] != keep) {
                generation_name(name, numbers[i]);
                if (join(path, catalog->root, "Catalog", name) == PAS_OK)
                    DeleteFile((CONST_STRPTR)path);
            }
    return PAS_OK;
}

/* ---- manifests --------------------------------------------------------- */

static LONG manifest_path(const struct PasCatalog *catalog, const uint8_t *id, const char *suffix,
                          char *path)
{
    char name[PAS_DIGEST_HEX + 16];
    pas_hex_encode(id, name);
    for (int i = 0; suffix[i]; ++i) {
        name[PAS_DIGEST_HEX + i] = suffix[i];
        name[PAS_DIGEST_HEX + i + 1] = 0;
    }
    return join(path, catalog->root, "Catalog/Packages", name);
}

struct LoadedManifest {
    struct pas_manifest manifest;
    struct pas_file *files;
    char *text;
};

static void free_manifest(struct LoadedManifest *loaded)
{
    FreeVec(loaded->files);
    FreeVec(loaded->text);
    loaded->files = NULL;
    loaded->text = NULL;
}

/* Reads a manifest and checks that its bytes are its id. */
static LONG load_manifest(const struct PasCatalog *catalog, const uint8_t *id,
                          struct LoadedManifest *loaded)
{
    char path[PATH_BYTES];
    ULONG length;
    uint8_t digest[PAS_DIGEST_BYTES];
    loaded->files = NULL;
    loaded->text = NULL;
    LONG status = manifest_path(catalog, id, ".manifest", path);
    if (status == PAS_OK)
        status = read_file(path, PAS_MANIFEST_MAX_BYTES, &loaded->text, &length);
    if (status == PAS_NOT_FOUND)
        status = PAS_MALFORMED; /* the index names a package whose manifest is gone */
    if (status != PAS_OK)
        return status;
    if (pas_sha256(loaded->text, length, digest) != 0 || pas_digest_compare(digest, id)) {
        free_manifest(loaded);
        return PAS_MALFORMED;
    }
    loaded->files = AllocVec(sizeof(struct pas_file) * PAS_MANIFEST_MAX_FILES, MEMF_ANY | MEMF_CLEAR);
    if (!loaded->files) {
        free_manifest(loaded);
        return PAS_NO_MEMORY;
    }
    status = pas_manifest_parse(loaded->text, length, &loaded->manifest, loaded->files);
    if (status != PAS_OK)
        free_manifest(loaded);
    return status;
}

/* Publishes a manifest: written under a temporary name, then renamed. An
 * existing valid copy is kept; an invalid one is replaced. */
static LONG store_manifest(const struct PasCatalog *catalog, const uint8_t *id, const char *text,
                           ULONG length)
{
    struct LoadedManifest existing;
    if (load_manifest(catalog, id, &existing) == PAS_OK) {
        free_manifest(&existing);
        return PAS_OK;
    }
    char final_path[PATH_BYTES], temporary[PATH_BYTES];
    LONG status = make_directories(catalog);
    if (status == PAS_OK)
        status = manifest_path(catalog, id, ".manifest", final_path);
    if (status == PAS_OK)
        status = manifest_path(catalog, id, ".tmp", temporary);
    if (status == PAS_OK)
        status = write_file(temporary, text, length);
    if (status != PAS_OK)
        return status;
    DeleteFile((CONST_STRPTR)final_path);
    if (!Rename((CONST_STRPTR)temporary, (CONST_STRPTR)final_path)) {
        DeleteFile((CONST_STRPTR)temporary);
        return PAS_IO;
    }
    struct LoadedManifest check;
    status = load_manifest(catalog, id, &check);
    if (status == PAS_OK)
        free_manifest(&check);
    return status == PAS_OK ? PAS_OK : PAS_IO;
}

/* Removes temporaries left by an interrupted publication. Called with the
 * catalog lock held exclusively, so no publication is in progress. */
static void remove_temporaries(const struct PasCatalog *catalog)
{
    char path[PATH_BYTES], file[PATH_BYTES];
    if (join(path, catalog->root, "Catalog/Packages", NULL) != PAS_OK)
        return;
    BPTR dir = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!dir)
        return;
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(dir, fib)) {
        /* Collect names first: deleting while scanning disturbs ExNext. */
        char names[8][PAS_DIGEST_HEX + 8];
        ULONG found, deleted;
        do {
            found = deleted = 0;
            while (found < 8 && ExNext(dir, fib)) {
                const char *name = (const char *)fib->fib_FileName;
                const size_t n = text_length(name);
                if (fib->fib_DirEntryType < 0 && n == PAS_DIGEST_HEX + 4 &&
                    name[n - 4] == '.' && name[n - 3] == 't' && name[n - 2] == 'm' &&
                    name[n - 1] == 'p') {
                    pas_copy(names[found], name, n + 1);
                    ++found;
                }
            }
            for (ULONG i = 0; i < found; ++i)
                if (join(file, path, names[i], NULL) == PAS_OK && DeleteFile((CONST_STRPTR)file))
                    ++deleted;
            if (deleted && !Examine(dir, fib))
                break;
        } while (deleted); /* rescan only after progress */
    }
    if (fib)
        FreeDosObject(DOS_FIB, fib);
    UnLock(dir);
}

/* ---- files: quick check and hashing ------------------------------------ */

struct FileState {
    char path[PATH_BYTES]; /* canonical, from NameFromLock */
    UQUAD size;
    struct pas_date date;
    uint8_t head[8];
    ULONG head_bytes;
};

/* Opens path, records canonical name, size and date. */
static LONG open_examined(const char *path, struct FileState *state, BPTR *result,
                          ULONG *availability)
{
    *result = BNULL;
    *availability = PAS_AVAIL_MISSING;
    BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!lock) {
        *availability = unavailable_kind(IoErr(), path);
        return PAS_UNAVAILABLE;
    }
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (!fib) {
        UnLock(lock);
        return PAS_NO_MEMORY;
    }
    LONG status = PAS_OK;
    if (!Examine(lock, fib))
        status = PAS_IO;
    else if (fib->fib_DirEntryType >= 0)
        status = PAS_UNAVAILABLE; /* a directory is not a model file */
    else if (!NameFromLock(lock, (STRPTR)state->path, PATH_BYTES))
        status = IoErr() == ERROR_LINE_TOO_LONG ? PAS_LIMIT : PAS_IO;
    else
        to_date(&fib->fib_Date, &state->date);
    FreeDosObject(DOS_FIB, fib);
    if (status != PAS_OK) {
        UnLock(lock);
        return status;
    }
    BPTR file = OpenFromLock(lock);
    if (!file) {
        *availability = unavailable_kind(IoErr(), path);
        UnLock(lock);
        return PAS_UNAVAILABLE;
    }
    const QUAD size = GetFileSize64(file);
    if (size < 0) {
        Close(file);
        return PAS_IO;
    }
    state->size = (UQUAD)size;
    *result = file;
    *availability = PAS_AVAIL_UNCHANGED;
    return PAS_OK;
}

static ULONG quick_check(const char *path, UQUAD size, const struct pas_date *date)
{
    struct FileState state;
    BPTR file;
    ULONG availability;
    if (open_examined(path, &state, &file, &availability) != PAS_OK)
        return availability == PAS_AVAIL_UNCHANGED ? PAS_AVAIL_MISSING : availability;
    Close(file);
    return state.size == size && same_date(&state.date, date) ? PAS_AVAIL_UNCHANGED
                                                              : PAS_AVAIL_MODIFIED;
}

static int report(struct Hook *hook, struct PasProgress *progress)
{
    return hook && CallHookPkt(hook, NULL, progress) != 0;
}

/* Hashes an open file in bounded chunks. The file must keep the size and
 * date seen when it was opened, or the result is PAS_MODIFIED. */
static LONG hash_open_file(BPTR file, struct FileState *state, struct Hook *hook,
                           ULONG index, ULONG count, uint8_t digest[PAS_DIGEST_BYTES])
{
    char *buffer = AllocVec(CHUNK, MEMF_ANY);
    if (!buffer)
        return PAS_NO_MEMORY;
    pas_sha256_ctx ctx;
    struct PasProgress progress = {sizeof(progress), index, count, 0, state->size};
    LONG status = pas_sha256_init(&ctx) ? PAS_IO : PAS_OK;
    state->head_bytes = 0;
    if (status == PAS_OK && report(hook, &progress))
        status = PAS_CANCELED;
    while (status == PAS_OK) {
        const LONG got = Read(file, buffer, CHUNK);
        if (got < 0) {
            status = PAS_IO;
            break;
        }
        if (!got)
            break;
        while (state->head_bytes < sizeof(state->head) && state->head_bytes < (ULONG)got + progress.done) {
            state->head[state->head_bytes] = (uint8_t)buffer[state->head_bytes - progress.done];
            ++state->head_bytes;
        }
        if (pas_sha256_update(&ctx, buffer, (size_t)got))
            status = PAS_IO;
        progress.done += (UQUAD)got;
        if (progress.done <= state->size && report(hook, &progress))
            status = PAS_CANCELED;
    }
    if (pas_sha256_final(&ctx, digest) && status == PAS_OK)
        status = PAS_IO;
    pas_sha256_free(&ctx);
    FreeVec(buffer);
    /* More bytes than the reported size, by whole multiples of 4 GiB: the
     * file system reports the size modulo 2^32 (hosted emul-handler, found
     * 2026-12-13). Such a volume is not large-file capable. */
    if (status == PAS_OK && progress.done > state->size &&
        (progress.done - state->size) % ((UQUAD)1 << 32) == 0)
        status = PAS_LARGE_FILE;
    else if (status == PAS_OK && progress.done != state->size)
        status = PAS_MODIFIED;
    if (status == PAS_OK) {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        struct pas_date after;
        if (!fib || !ExamineFH(file, fib))
            status = PAS_IO;
        else {
            to_date(&fib->fib_Date, &after);
            if (!same_date(&after, &state->date) || GetFileSize64(file) != (QUAD)state->size)
                status = PAS_MODIFIED;
        }
        if (fib)
            FreeDosObject(DOS_FIB, fib);
    }
    return status;
}

#ifdef PAS_CONVENTIONAL_SQLITE
/* The Unix file layer has no reliable record locks here. The resident library
 * exclusively owns this VFS while catalog_lock is held. Each operation opens
 * and closes its own SQLite connections within that interval. */
struct SqlCatalogSession {
    sqlite3_vfs vfs;
    APTR window;
};

static int sql_full_path(sqlite3_vfs *vfs, const char *path, int capacity, char *output)
{
    (void)vfs;
    const size_t length = text_length(path);
    if (length >= (size_t)capacity)
        return SQLITE_CANTOPEN;
    pas_copy(output, path, length + 1);
    return SQLITE_OK;
}

static LONG sql_begin(struct SqlCatalogSession *session)
{
    ObtainSemaphore(&catalog_lock);
    session->window = quiet_begin();
    if (sqlite3_initialize() == SQLITE_OK && pas_sqlite_vfs(&session->vfs) == SQLITE_OK) {
        session->vfs.zName = "passarela-native";
        session->vfs.xFullPathname = sql_full_path;
        if (sqlite3_vfs_register(&session->vfs, 0) == SQLITE_OK)
            return PAS_OK;
    }
    sqlite3_shutdown();
    quiet_end(session->window);
    ReleaseSemaphore(&catalog_lock);
    return PAS_IO;
}

static void sql_end(struct SqlCatalogSession *session)
{
    sqlite3_vfs_unregister(&session->vfs);
    sqlite3_shutdown();
    quiet_end(session->window);
    ReleaseSemaphore(&catalog_lock);
}

static LONG check_directory(BPTR lock, const char *path)
{
    struct FileInfoBlock *info = AllocDosObject(DOS_FIB, NULL);
    if (!info)
        return PAS_NO_MEMORY;
    char actual[PATH_BYTES];
    LONG status = Examine(lock, info) && info->fib_DirEntryType > 0 &&
                  NameFromLock(lock, (STRPTR)actual, sizeof(actual)) &&
                  !pas_alias_compare(path, actual) ? PAS_OK : PAS_UNSUPPORTED;
    FreeDosObject(DOS_FIB, info);
    return status;
}

static LONG sql_path(const char *root, BOOL create, char *database)
{
    static const char marker[] = "passarela-conventional-catalog 1\n";
    char directory[PATH_BYTES], marker_path[PATH_BYTES], catalogs[PATH_BYTES];
    LONG status = join(directory, root, "Passarela", NULL);
    if (status == PAS_OK)
        status = join(marker_path, directory, ".passarela-catalog", NULL);
    if (status == PAS_OK)
        status = join(catalogs, directory, "catalogs", NULL);
    if (status == PAS_OK)
        status = join(database, catalogs, "catalog.db", NULL);
    if (status != PAS_OK)
        return status;
    /* Check the volume before creating any marker or reserved directory. */
    if (create && pas_sync_parent_volume(directory))
        return PAS_IO;

    BPTR lock = Lock((CONST_STRPTR)directory, SHARED_LOCK);
    BOOL made = FALSE;
    if (!lock && IoErr() == ERROR_OBJECT_NOT_FOUND && create) {
        lock = CreateDir((CONST_STRPTR)directory);
        made = lock != 0;
    }
    if (!lock)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? PAS_NOT_FOUND : PAS_UNAVAILABLE;
    status = check_directory(lock, directory);
    UnLock(lock);
    if (status != PAS_OK)
        return status;

    if (made) {
        status = write_file(marker_path, marker, sizeof(marker) - 1);
        if (status != PAS_OK || pas_sync_parent_volume(marker_path))
            return PAS_IO;
    } else {
        char *text = NULL;
        ULONG bytes = 0;
        status = read_file(marker_path, sizeof(marker), &text, &bytes);
        const BOOL matches = status == PAS_OK && bytes == sizeof(marker) - 1 &&
                             !pas_alias_compare(text, marker);
        FreeVec(text);
        if (!matches)
            return status == PAS_NO_MEMORY ? status : PAS_UNSUPPORTED;
    }

    lock = Lock((CONST_STRPTR)catalogs, SHARED_LOCK);
    if (!lock && IoErr() == ERROR_OBJECT_NOT_FOUND && create)
        lock = CreateDir((CONST_STRPTR)catalogs);
    if (!lock)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? PAS_NOT_FOUND : PAS_UNAVAILABLE;
    status = check_directory(lock, catalogs);
    UnLock(lock);
    return status;
}

static LONG sql_open_root(const char *root, BOOL write, BOOL create, sqlite3 **db)
{
    char database[PATH_BYTES];
    *db = NULL;
    LONG status = sql_path(root, create, database);
    if (status != PAS_OK)
        return status;
    BPTR lock = Lock((CONST_STRPTR)database, SHARED_LOCK);
    if (lock) {
        char actual[PATH_BYTES];
        BOOL exact = NameFromLock(lock, (STRPTR)actual, sizeof(actual)) &&
                     !pas_alias_compare(database, actual);
        UnLock(lock);
        if (!exact)
            return PAS_UNSUPPORTED;
    } else if (!create || IoErr() != ERROR_OBJECT_NOT_FOUND) {
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? PAS_NOT_FOUND : PAS_UNAVAILABLE;
    }
    int flags = write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
    if (create)
        flags |= SQLITE_OPEN_CREATE;
    int rc = sqlite3_open_v2(database, db, flags, "passarela-native");
    status = rc == SQLITE_OK ? PAS_OK : PAS_IO;
    if (status == PAS_OK && write &&
        sqlite3_exec(*db, "PRAGMA synchronous=EXTRA;", NULL, NULL, NULL) != SQLITE_OK)
        status = PAS_IO;
    if (status == PAS_OK)
        status = pas_sql_catalog_prepare(*db, create);
    if (status != PAS_OK) {
        sqlite3_close(*db);
        *db = NULL;
    }
    return status;
}

static LONG sql_roots(const struct PasCatalog *catalog, struct PasModelRoots *roots)
{
    roots->size = sizeof(*roots);
    if (!catalog->root[0])
        return get_model_roots(roots);
    roots->count = 1;
    roots->roots[0].status = PAS_OK;
    roots->roots[0].flags = 0;
    pas_copy(roots->roots[0].path, catalog->root, text_length(catalog->root) + 1);
    return PAS_OK;
}

#define SQL_ALIAS_LIMIT 4096
struct SqlAliasList {
    struct EnumEntry *entries;
    ULONG count;
    ULONG capacity;
};

static int sql_collect_alias(const char *alias, const uint8_t *id, void *context)
{
    struct SqlAliasList *list = context;
    if (list->count == SQL_ALIAS_LIMIT)
        return PAS_LIMIT;
    if (list->count == list->capacity) {
        ULONG capacity = list->capacity ? list->capacity * 2 : 16;
        struct EnumEntry *entries = AllocVec(capacity * sizeof(*entries), MEMF_ANY);
        if (!entries)
            return PAS_NO_MEMORY;
        if (list->count)
            pas_copy(entries, list->entries, list->count * sizeof(*entries));
        FreeVec(list->entries);
        list->entries = entries;
        list->capacity = capacity;
    }
    STRPTR copy = AllocVec(text_length(alias) + 1, MEMF_ANY);
    if (!copy)
        return PAS_NO_MEMORY;
    pas_copy(copy, alias, text_length(alias) + 1);
    struct EnumEntry *entry = &list->entries[list->count++];
    entry->alias = copy;
    pas_copy(entry->id.digest, id, PAS_DIGEST_BYTES);
    return PAS_OK;
}

static LONG sql_enumerate(const struct PasCatalog *catalog, struct PasEnumeration **result)
{
    struct PasModelRoots *roots = AllocVec(sizeof(*roots), MEMF_ANY);
    if (!roots)
        return PAS_NO_MEMORY;
    LONG status = sql_roots(catalog, roots);
    struct SqlAliasList aliases = {0};
    struct SqlCatalogSession session;
    if (status == PAS_OK && (status = sql_begin(&session)) == PAS_OK) {
        for (ULONG i = 0; i < roots->count && status == PAS_OK; ++i) {
            const struct PasModelRoot *root = &roots->roots[i];
            if (root->status != PAS_OK)
                continue;
            sqlite3 *db;
            LONG open_status = sql_open_root((const char *)root->path, FALSE, FALSE, &db);
            if (open_status == PAS_OK)
                status = pas_sql_visit_aliases(db, sql_collect_alias, &aliases);
            else if (open_status != PAS_NOT_FOUND && (catalog->root[0] || open_status != PAS_UNAVAILABLE))
                status = open_status;
            sqlite3_close(db);
        }
        sql_end(&session);
    }
    if (status == PAS_OK) {
        size_t strings = 0;
        for (ULONG i = 0; i < aliases.count; ++i)
            strings += text_length((const char *)aliases.entries[i].alias) + 1;
        struct PasEnumeration *list = AllocVec(sizeof(*list) + aliases.count * sizeof(struct EnumEntry) +
                                                strings, MEMF_ANY | MEMF_CLEAR);
        if (!list) {
            status = PAS_NO_MEMORY;
        } else {
            list->magic = ENUM_MAGIC;
            list->count = aliases.count;
            list->entries = (struct EnumEntry *)(list + 1);
            char *name = (char *)(list->entries + list->count);
            for (ULONG i = 0; i < list->count; ++i) {
                const char *alias = (const char *)aliases.entries[i].alias;
                size_t bytes = text_length(alias) + 1;
                list->entries[i] = aliases.entries[i];
                pas_copy(name, alias, bytes);
                list->entries[i].alias = (STRPTR)name;
                name += bytes;
            }
            count_object(1);
            *result = list;
        }
    }
    for (ULONG i = 0; i < aliases.count; ++i)
        FreeVec(aliases.entries[i].alias);
    FreeVec(aliases.entries);
    FreeVec(roots);
    return status;
}
#endif

/* ---- public functions --------------------------------------------------- */

static LONG get_model_roots(struct PasModelRoots *result)
{
    if (!result || result->size < sizeof(*result) || !is_process())
        return PAS_INVALID;
    result->count = 0;
    APTR quiet = quiet_begin();
    CONST_STRPTR name = (CONST_STRPTR)"MODELS:";
    struct DevProc *proc = GetDeviceProc(name, NULL);
    LONG status = proc ? PAS_OK : PAS_UNAVAILABLE;

    while (proc) {
        if (result->count == PAS_MODEL_ROOTS_MAX) {
            FreeDeviceProc(proc);
            status = PAS_LIMIT;
            break;
        }

        struct PasModelRoot *root = &result->roots[result->count];
        root->status = PAS_UNAVAILABLE;
        root->flags = 0;
        root->path[0] = 0;
        BPTR lock = proc->dvp_Lock;
        BOOL temporary = !lock;
        if (temporary)
            lock = Lock(name, SHARED_LOCK);
        if (lock && NameFromLock(lock, root->path, sizeof(root->path))) {
            root->status = PAS_OK;
            struct InfoData info;
            if (Info(lock, &info) && info.id_DiskState == ID_WRITE_PROTECTED)
                root->flags |= PAS_MODEL_ROOT_READ_ONLY;
        }
        if (temporary && lock)
            UnLock(lock);
        if (root->status != PAS_OK)
            root->path[0] = 0;

        BOOL duplicate = FALSE;
        if (root->status == PAS_OK) {
            for (ULONG j = 0; j < result->count; ++j) {
                if (result->roots[j].status == PAS_OK &&
                    !pas_alias_compare((const char *)root->path,
                                       (const char *)result->roots[j].path)) {
                    duplicate = TRUE;
                    break;
                }
            }
        }
        if (!duplicate)
            ++result->count;

        if (!(proc->dvp_Flags & DVPF_ASSIGN)) {
            FreeDeviceProc(proc);
            break;
        }
        proc = GetDeviceProc(name, proc);
        if (!proc && IoErr() != ERROR_NO_MORE_ENTRIES)
            status = PAS_IO;
    }
    quiet_end(quiet);
    return status;
}

LONG PasGetModelRoots(struct PasModelRoots *result)
{
    return get_model_roots(result);
}

LONG PasOpenCatalog(const struct TagItem *tags, struct PasCatalog **result)
{
    if (!result)
        return PAS_INVALID;
    *result = NULL;
    if (!is_process())
        return PAS_INVALID;
    BOOL conventional = GetTagData(PASA_Conventional, FALSE, (struct TagItem *)tags);
#ifndef PAS_CONVENTIONAL_SQLITE
    if (conventional)
        return PAS_UNSUPPORTED;
#endif
    const char *root = (const char *)GetTagData(PASA_Root, conventional ? 0 : (IPTR)"PASSARELA:",
                                               (struct TagItem *)tags);
    if (root && !pas_valid_path(root))
        return PAS_INVALID;
    struct PasCatalog *catalog = AllocVec(sizeof(*catalog), MEMF_ANY | MEMF_CLEAR);
    if (!catalog)
        return PAS_NO_MEMORY;
    catalog->conventional = conventional;
    if (root) {
        APTR quiet = quiet_begin();
        BOOL physical = TRUE;
        if (conventional) {
            struct DevProc *proc = GetDeviceProc((CONST_STRPTR)root, NULL);
            if (proc) {
                physical = !(proc->dvp_Flags & DVPF_ASSIGN);
                FreeDeviceProc(proc);
            }
        }
        BPTR lock = physical ? Lock((CONST_STRPTR)root, SHARED_LOCK) : 0;
        BOOL resolved = lock && (!conventional ||
                         NameFromLock(lock, (STRPTR)catalog->root, sizeof(catalog->root)));
        if (lock)
            UnLock(lock);
        quiet_end(quiet);
        if (!resolved) {
            FreeVec(catalog);
            return physical ? PAS_UNAVAILABLE : PAS_INVALID;
        }
        if (!conventional)
            pas_copy(catalog->root, root, text_length(root) + 1);
    }
    catalog->magic = CATALOG_MAGIC;
    count_object(1);
    *result = catalog;
    return PAS_OK;
}

LONG PasCloseCatalog(struct PasCatalog *catalog)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC)
        return PAS_INVALID;
    catalog->magic = 0;
    FreeVec(catalog);
    count_object(-1);
    return PAS_OK;
}

static int valid_optional(CONST_STRPTR value)
{
    return !value || pas_valid_value((const char *)value);
}

LONG PasRegister(struct PasCatalog *catalog, const struct PasPackageSpec *spec, struct Hook *progress,
                struct PasPackageId *result)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !spec || !result || !is_process() ||
        spec->size < sizeof(*spec) || !spec->files || !spec->file_count ||
        spec->file_count > PAS_MANIFEST_MAX_FILES || !pas_valid_alias((const char *)spec->alias) ||
        !valid_optional(spec->modality) || !valid_optional(spec->license) ||
        !valid_optional(spec->provenance))
        return PAS_INVALID;
    const ULONG count = spec->file_count;
    for (ULONG i = 0; i < count; ++i) {
        const struct PasFileSpec *f = &spec->files[i];
        if (f->size < sizeof(*f) || !f->path || !pas_valid_path((const char *)f->path) ||
            (f->role && !pas_valid_token((const char *)f->role)) ||
            (f->format && !pas_valid_token((const char *)f->format)))
            return PAS_INVALID;
    }

    struct pas_file *files = AllocVec(sizeof(*files) * count, MEMF_ANY | MEMF_CLEAR);
    struct pas_location_rec *locations = AllocVec(sizeof(*locations) * count, MEMF_ANY | MEMF_CLEAR);
    struct FileState *states = AllocVec(sizeof(*states) * count, MEMF_ANY | MEMF_CLEAR);
    char *text = NULL;
    LONG status = files && locations && states ? PAS_OK : PAS_NO_MEMORY;
    struct pas_date stamp;
    now(&stamp);

    /* Hash every file without holding the catalog lock. */
    APTR quiet = quiet_begin();
    for (ULONG i = 0; status == PAS_OK && i < count; ++i) {
        const struct PasFileSpec *f = &spec->files[i];
        BPTR file;
        ULONG availability;
        status = open_examined((const char *)f->path, &states[i], &file, &availability);
        if (status != PAS_OK)
            break;
        status = hash_open_file(file, &states[i], progress, i, count, files[i].sha256);
        Close(file);
        if (status != PAS_OK)
            break;
        files[i].name = f->name ? (const char *)f->name : (const char *)FilePart(f->path);
        files[i].role = f->role ? (const char *)f->role : "other";
        files[i].size = states[i].size;
        if (f->format) {
            files[i].format = (const char *)f->format;
            files[i].format_evidence = PAS_EVIDENCE_DECLARED;
        } else if ((files[i].format = pas_infer_format(states[i].head, states[i].head_bytes))) {
            files[i].format_evidence = PAS_EVIDENCE_INFERRED;
        }
        struct pas_location_rec *l = &locations[i];
        pas_copy(l->artifact, files[i].sha256, PAS_DIGEST_BYTES);
        l->size = states[i].size;
        l->date = states[i].date;
        l->integrity = PAS_INTEGRITY_VERIFIED; /* hashed just now */
        l->verified = stamp;
        l->path = states[i].path;
    }
    quiet_end(quiet);

    struct pas_manifest manifest = {(const char *)spec->modality, (const char *)spec->license,
                                   (const char *)spec->provenance, count, files};
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        if (status == PAS_OK && !catalog->root[0])
            status = PAS_INVALID;
        struct SqlCatalogSession session;
        if (status == PAS_OK && (status = sql_begin(&session)) == PAS_OK) {
            sqlite3 *db = NULL;
            for (ULONG i = 0; status == PAS_OK && i < count; ++i) {
                ULONG availability = quick_check(locations[i].path, locations[i].size, &locations[i].date);
                if (availability != PAS_AVAIL_UNCHANGED)
                    status = availability == PAS_AVAIL_MODIFIED ? PAS_MODIFIED : PAS_UNAVAILABLE;
            }
            if (status == PAS_OK)
                status = sql_open_root(catalog->root, TRUE, TRUE, &db);
            if (status == PAS_OK)
                status = pas_sql_register(db, (const char *)spec->alias, &manifest, locations,
                                          stamp, result->digest);
            sqlite3_close(db);
            sql_end(&session);
        }
        FreeVec(states);
        FreeVec(locations);
        FreeVec(files);
        return status;
    }
#endif
    struct pas_package_rec package;
    size_t length = 0;
    if (status == PAS_OK) {
        length = pas_manifest_write(&manifest, NULL, 0);
        if (!length)
            status = PAS_INVALID; /* invalid names, or duplicate names */
        else if (length > PAS_MANIFEST_MAX_BYTES)
            status = PAS_LIMIT;
    }
    if (status == PAS_OK && !(text = AllocVec(length, MEMF_ANY)))
        status = PAS_NO_MEMORY;
    if (status == PAS_OK) {
        pas_manifest_write(&manifest, text, length);
        if (pas_sha256(text, length, package.id))
            status = PAS_IO;
        package.source = source_kind;
        package.registered = stamp;
    }
    if (status == PAS_OK) {
        ObtainSemaphore(&catalog_lock);
        remove_temporaries(catalog);
        struct LoadedIndex loaded;
        status = load_index(catalog, &loaded);
        if (status == PAS_OK)
            status = store_manifest(catalog, package.id, text, (ULONG)length);
        if (status == PAS_OK) {
            struct pas_change change = {&package, (const char *)spec->alias, package.id, 0,
                                       count, locations};
            struct pas_index next;
            status = pas_index_apply(&loaded.index, &change, &allocator, &next);
            if (status == PAS_OK) {
                status = store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
                pas_index_free(&next, &allocator);
            }
        }
        free_loaded(&loaded);
        ReleaseSemaphore(&catalog_lock);
    }
    if (status == PAS_OK)
        pas_copy(result->digest, package.id, PAS_DIGEST_BYTES);
    FreeVec(text);
    FreeVec(states);
    FreeVec(locations);
    FreeVec(files);
    return status;
}

LONG PasUnregister(struct PasCatalog *catalog, CONST_STRPTR alias)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !is_process() ||
        !pas_valid_alias((const char *)alias))
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        if (!catalog->root[0])
            return PAS_INVALID;
        struct SqlCatalogSession session;
        LONG status = sql_begin(&session);
        if (status == PAS_OK) {
            sqlite3 *db;
            status = sql_open_root(catalog->root, TRUE, FALSE, &db);
            if (status == PAS_OK)
                status = pas_sql_unregister(db, (const char *)alias);
            sqlite3_close(db);
            sql_end(&session);
        }
        return status;
    }
#endif
    return PAS_UNSUPPORTED;
}

LONG PasSetAlias(struct PasCatalog *catalog, CONST_STRPTR alias, const struct PasPackageId *package,
                ULONG flags)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !package || !is_process() ||
        !pas_valid_alias((const char *)alias) || (flags & ~PAS_ALIAS_REPLACE))
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        if (!catalog->root[0])
            return PAS_INVALID;
        struct SqlCatalogSession session;
        LONG status = sql_begin(&session);
        if (status == PAS_OK) {
            sqlite3 *db;
            status = sql_open_root(catalog->root, TRUE, FALSE, &db);
            if (status == PAS_OK)
                status = pas_sql_set_alias(db, (const char *)alias, package->digest, flags & PAS_ALIAS_REPLACE);
            sqlite3_close(db);
            sql_end(&session);
        }
        return status;
    }
#endif
    ObtainSemaphore(&catalog_lock);
    struct LoadedIndex loaded;
    LONG status = load_index(catalog, &loaded);
    if (status == PAS_OK) {
        struct pas_change change = {NULL, (const char *)alias, package->digest,
                                   flags & PAS_ALIAS_REPLACE ? PAS_CHANGE_REPLACE_ALIAS : 0, 0, NULL};
        struct pas_index next;
        status = pas_index_apply(&loaded.index, &change, &allocator, &next);
        if (status == PAS_OK) {
            status = store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
            pas_index_free(&next, &allocator);
        }
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
    return status;
}

LONG PasEnumerate(struct PasCatalog *catalog, struct PasEnumeration **result)
{
    if (!result)
        return PAS_INVALID;
    *result = NULL;
    if (!catalog || catalog->magic != CATALOG_MAGIC || !is_process())
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional)
        return sql_enumerate(catalog, result);
#endif
    ObtainSemaphoreShared(&catalog_lock);
    struct LoadedIndex loaded;
    LONG status = load_index(catalog, &loaded);
    struct PasEnumeration *list = NULL;
    if (status == PAS_OK) {
        const struct pas_index *x = &loaded.index;
        /* One entry per alias, then one per package that no alias names. */
        ULONG count = x->alias_count, strings = 0;
        for (ULONG i = 0; i < x->alias_count; ++i)
            strings += (ULONG)text_length(x->aliases[i].name) + 1;
        for (ULONG p = 0; p < x->package_count; ++p) {
            ULONG named = 0;
            for (ULONG a = 0; a < x->alias_count && !named; ++a)
                named = !pas_digest_compare(x->aliases[a].package, x->packages[p].id);
            count += !named;
        }
        list = AllocVec(sizeof(*list) + sizeof(struct EnumEntry) * count + strings,
                        MEMF_ANY | MEMF_CLEAR);
        if (!list)
            status = PAS_NO_MEMORY;
        else {
            list->magic = ENUM_MAGIC;
            list->entries = (struct EnumEntry *)(list + 1);
            char *text = (char *)(list->entries + count);
            for (ULONG i = 0; i < x->alias_count; ++i) {
                struct EnumEntry *e = &list->entries[list->count++];
                pas_copy(e->id.digest, x->aliases[i].package, PAS_DIGEST_BYTES);
                const size_t n = text_length(x->aliases[i].name) + 1;
                pas_copy(text, x->aliases[i].name, n);
                e->alias = (STRPTR)text;
                text += n;
            }
            for (ULONG p = 0; p < x->package_count; ++p) {
                ULONG named = 0;
                for (ULONG a = 0; a < x->alias_count && !named; ++a)
                    named = !pas_digest_compare(x->aliases[a].package, x->packages[p].id);
                if (!named)
                    pas_copy(list->entries[list->count++].id.digest, x->packages[p].id,
                            PAS_DIGEST_BYTES);
            }
        }
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
    if (status == PAS_OK) {
        count_object(1);
        *result = list;
    }
    return status;
}

LONG PasGetEntry(struct PasEnumeration *list, ULONG index, struct PasEntry *entry)
{
    if (!list || list->magic != ENUM_MAGIC || !entry || entry->size < sizeof(*entry))
        return PAS_INVALID;
    if (index >= list->count)
        return PAS_NOT_FOUND;
    entry->id = list->entries[index].id;
    entry->alias = list->entries[index].alias;
    return PAS_OK;
}

LONG PasFreeEnumeration(struct PasEnumeration *list)
{
    if (!list || list->magic != ENUM_MAGIC)
        return PAS_INVALID;
    list->magic = 0;
    FreeVec(list);
    count_object(-1);
    return PAS_OK;
}

/* Copies text into the lease's string area. */
static STRPTR lease_text(struct PasLease *lease, const char *text)
{
    if (!text)
        return NULL;
    const size_t n = text_length(text) + 1;
    if ((size_t)(lease->strings_end - lease->strings) < n)
        return NULL; /* sizing error; never write past the lease */
    STRPTR copy = (STRPTR)lease->strings;
    pas_copy(copy, text, n);
    lease->strings += n;
    return copy;
}

static size_t text_bytes(const char *text)
{
    return text ? text_length(text) + 1 : 0;
}

static const struct pas_location_rec *lease_location(const struct pas_index *index,
                                                      const struct pas_location_rec *ordered,
                                                      const struct pas_manifest *manifest, unsigned i)
{
    if (ordered)
        return &ordered[i];
    int location = pas_index_find_location(index, manifest->files[i].sha256);
    return location < 0 ? NULL : &index->locations[location];
}

/* Copies one complete placement into an independent lease snapshot. */
static LONG build_lease(const struct pas_index *index, const struct pas_location_rec *ordered,
                        const struct pas_package_rec *package, const char *alias,
                        const struct pas_manifest *m, struct PasLease **result)
{
    const uint8_t *id = package->id;
    /* Absent values are reported as "unknown": size them as such. */
    static const char unknown[] = "unknown";
    size_t strings = text_bytes(alias) + text_bytes(m->modality ? m->modality : unknown) +
                     text_bytes(m->license ? m->license : unknown) + text_bytes(m->provenance) +
                     text_bytes(package->source);
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct pas_file *f = &m->files[i];
        const struct pas_location_rec *location = lease_location(index, ordered, m, i);
        strings += text_bytes(f->name) + text_bytes(f->role) +
                   text_bytes(f->format ? f->format : unknown) +
                   (location ? text_bytes(location->path) : 0);
    }
    const size_t bytes = sizeof(struct PasLease) + sizeof(struct LeaseFile) * m->file_count + strings;
    struct PasLease *lease = AllocVec(bytes, MEMF_ANY | MEMF_CLEAR);
    if (!lease)
        return PAS_NO_MEMORY;
    lease->files = (struct LeaseFile *)(lease + 1);
    lease->strings = (char *)(lease->files + m->file_count);
    lease->strings_end = (char *)lease + bytes;
    pas_copy(lease->id.digest, id, PAS_DIGEST_BYTES);
    lease->alias = lease_text(lease, alias);
    lease->modality = lease_text(lease, m->modality ? m->modality : unknown);
    lease->modality_evidence = m->modality ? PAS_EVIDENCE_DECLARED : PAS_EVIDENCE_UNKNOWN;
    lease->license = lease_text(lease, m->license ? m->license : unknown);
    lease->license_evidence = m->license ? PAS_EVIDENCE_DECLARED : PAS_EVIDENCE_UNKNOWN;
    lease->provenance = lease_text(lease, m->provenance);
    lease->source = lease_text(lease, package->source);
    from_date(&package->registered, &lease->registered);
    lease->file_count = m->file_count;
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct pas_file *f = &m->files[i];
        struct LeaseFile *out = &lease->files[i];
        const struct pas_location_rec *location = lease_location(index, ordered, m, i);
        out->name = lease_text(lease, f->name);
        out->role = lease_text(lease, f->role);
        out->format = lease_text(lease, f->format ? f->format : unknown);
        out->format_evidence = (ULONG)f->format_evidence;
        out->bytes = f->size;
        pas_copy(out->sha256, f->sha256, PAS_DIGEST_BYTES);
        out->availability = PAS_AVAIL_UNCHECKED;
        out->integrity = PAS_INTEGRITY_UNVERIFIED;
        out->last_integrity = PAS_INTEGRITY_UNVERIFIED;
        if (location) {
            const struct pas_location_rec *r = location;
            out->path = lease_text(lease, r->path);
            out->recorded = r->date;
            out->recorded_size = r->size;
            out->last_integrity = (ULONG)r->integrity;
            from_date(&r->verified, &out->last_verified);
        } else {
            out->availability = PAS_AVAIL_MISSING;
        }
        lease->total += f->size;
    }
    lease->magic = LEASE_MAGIC;
    track_lease(lease);
    *result = lease;
    return PAS_OK;
}

#ifdef PAS_CONVENTIONAL_SQLITE
static LONG sql_resolve_catalog(const struct PasCatalog *catalog, const char *name,
                                const struct PasPlacementId *placement, struct PasLease **lease)
{
    struct PasModelRoots *roots = AllocVec(sizeof(*roots), MEMF_ANY);
    struct pas_sql_package *row = AllocVec(sizeof(*row), MEMF_ANY);
    LONG status = roots && row ? sql_roots(catalog, roots) : PAS_NO_MEMORY;
    struct SqlCatalogSession session;
    if (status == PAS_OK && (status = sql_begin(&session)) == PAS_OK) {
        BOOL unavailable = FALSE;
        for (ULONG i = 0; i < roots->count && status == PAS_OK; ++i) {
            const struct PasModelRoot *root = &roots->roots[i];
            if (root->status != PAS_OK) {
                unavailable = TRUE;
                continue;
            }
            sqlite3 *db;
            LONG found = sql_open_root((const char *)root->path, FALSE, FALSE, &db);
            if (found == PAS_OK)
                found = pas_sql_resolve(db, name, placement ? placement->digest : NULL, row);
            if (found == PAS_OK && *lease) {
                /* A root order is never an implicit placement choice. */
                status = PAS_AMBIGUOUS;
            } else if (found == PAS_OK) {
                struct pas_package_rec package = {.source = source_kind, .registered = row->registered};
                pas_copy(package.id, row->id, PAS_DIGEST_BYTES);
                status = build_lease(NULL, row->locations, &package, row->alias[0] ? row->alias : NULL,
                                     &row->parsed, lease);
                if (status == PAS_OK) {
                    pas_copy((*lease)->placement, row->placement, PAS_DIGEST_BYTES);
                    pas_copy((*lease)->catalog_root, root->path, text_length((const char *)root->path) + 1);
                }
            } else if (found == PAS_UNAVAILABLE && !catalog->root[0]) {
                unavailable = TRUE;
            } else if (found != PAS_NOT_FOUND) {
                status = found;
            }
            sqlite3_close(db);
        }
        if (status == PAS_OK && !*lease)
            status = unavailable ? PAS_UNAVAILABLE : PAS_NOT_FOUND;
        sql_end(&session);
    }
    if (status != PAS_OK && *lease) {
        free_lease_snapshot(*lease);
        *lease = NULL;
    }
    FreeVec(row);
    FreeVec(roots);
    return status;
}

static LONG sql_record_verification(const struct PasLease *lease)
{
    struct SqlCatalogSession session;
    LONG status = sql_begin(&session);
    if (status != PAS_OK)
        return status;
    sqlite3 *db;
    status = sql_open_root(lease->catalog_root, TRUE, FALSE, &db);
    if (status == PAS_OK && sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK)
        status = PAS_IO;
    for (ULONG i = 0; status == PAS_OK && i < lease->file_count; ++i) {
        const struct LeaseFile *f = &lease->files[i];
        if (!f->path || f->integrity == PAS_INTEGRITY_UNVERIFIED)
            continue;
        struct pas_location_rec location = {.path = (const char *)f->path,
                                            .date = f->recorded, .integrity = f->integrity};
        to_date(&f->last_verified, &location.verified);
        status = pas_sql_update_verification(db, lease->id.digest, lease->placement, i, &location);
    }
    if (status == PAS_OK && sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK)
        status = PAS_IO;
    if (db && status != PAS_OK)
        sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
    sqlite3_close(db);
    sql_end(&session);
    return status;
}
#endif

/* Rehashes one leased file and records the verification result. */
static void verify_file(struct LeaseFile *f, struct Hook *hook, ULONG index, ULONG count,
                        LONG *status)
{
    struct FileState state;
    BPTR file;
    ULONG availability;
    if (*status != PAS_OK || !f->path || open_examined((const char *)f->path, &state, &file,
                                                      &availability) != PAS_OK)
        return;
    uint8_t digest[PAS_DIGEST_BYTES];
    const LONG hashed = hash_open_file(file, &state, hook, index, count, digest);
    Close(file);
    if (hashed == PAS_CANCELED || hashed == PAS_NO_MEMORY) {
        *status = hashed;
        return;
    }
    if (hashed == PAS_OK && state.size == f->bytes && !pas_digest_compare(digest, f->sha256))
        f->integrity = PAS_INTEGRITY_VERIFIED;
    else if (hashed == PAS_OK)
        f->integrity = PAS_INTEGRITY_MISMATCH;
    if (f->integrity != PAS_INTEGRITY_UNVERIFIED) {
        f->last_integrity = f->integrity;
        DateStamp(&f->last_verified);
        if (f->integrity == PAS_INTEGRITY_VERIFIED) {
            /* Proven identical content: the quick check baseline moves to the
             * metadata seen now. */
            f->recorded = state.date;
            f->recorded_size = state.size;
        }
    }
}

/* Records verification results in a new index generation, for locations that
 * still name the same path. */
static void record_verification(const struct PasCatalog *catalog, const struct PasLease *lease)
{
    ObtainSemaphore(&catalog_lock);
    struct LoadedIndex loaded;
    if (load_index(catalog, &loaded) == PAS_OK) {
        struct pas_location_rec *updates = AllocVec(sizeof(*updates) * lease->file_count,
                                                   MEMF_ANY | MEMF_CLEAR);
        ULONG count = 0;
        for (ULONG i = 0; updates && i < lease->file_count; ++i) {
            const struct LeaseFile *f = &lease->files[i];
            const int l = pas_index_find_location(&loaded.index, f->sha256);
            if (f->integrity == PAS_INTEGRITY_UNVERIFIED || l < 0 || !f->path ||
                pas_alias_compare(loaded.index.locations[l].path, (const char *)f->path))
                continue;
            updates[count] = loaded.index.locations[l];
            updates[count].integrity = (int)f->integrity;
            to_date(&f->last_verified, &updates[count].verified);
            updates[count].date = f->recorded;
            updates[count].size = f->recorded_size;
            ++count;
        }
        if (count) {
            struct pas_change change = {NULL, NULL, NULL, 0, count, updates};
            struct pas_index next;
            if (pas_index_apply(&loaded.index, &change, &allocator, &next) == PAS_OK) {
                store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
                pas_index_free(&next, &allocator);
            }
        }
        FreeVec(updates);
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
}

/* The verdict of a strict resolve: every file available, and unchanged by
 * the quick check, or with verified content when verification was asked. */
static LONG lease_status(const struct PasLease *lease)
{
    for (ULONG i = 0; i < lease->file_count; ++i) {
        const struct LeaseFile *f = &lease->files[i];
        if (f->availability == PAS_AVAIL_MISSING || f->availability == PAS_AVAIL_OFFLINE)
            return PAS_UNAVAILABLE;
        if (lease->flags & PAS_RESOLVE_VERIFY) {
            if (f->integrity != PAS_INTEGRITY_VERIFIED)
                return PAS_INTEGRITY;
        } else if (f->availability != PAS_AVAIL_UNCHANGED) {
            return PAS_MODIFIED;
        }
    }
    return PAS_OK;
}

static LONG resolve_placement(struct PasCatalog *catalog, CONST_STRPTR name,
                              const struct PasPlacementId *placement, ULONG flags,
                              struct Hook *progress, struct PasLease **result)
{
    if (!result)
        return PAS_INVALID;
    *result = NULL;
    if (!catalog || catalog->magic != CATALOG_MAGIC || !name || !is_process() ||
        (flags & ~(PAS_RESOLVE_VERIFY | PAS_RESOLVE_ANY_STATE)))
        return PAS_INVALID;
    if (placement && (!catalog->conventional || !catalog->root[0]))
        return PAS_INVALID;
    const char *text = (const char *)name;
    uint8_t id[PAS_DIGEST_BYTES];
    const int by_id = pas_is_digest_text(text);
    if (by_id)
        pas_hex_decode(text, PAS_DIGEST_HEX, id);
    else if (!pas_valid_alias(text))
        return PAS_INVALID;

    struct PasLease *lease = NULL;
    LONG status;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional)
        status = sql_resolve_catalog(catalog, text, placement, &lease);
    else
#endif
    {
        ObtainSemaphoreShared(&catalog_lock);
        struct LoadedIndex loaded;
        status = load_index(catalog, &loaded);
        if (status == PAS_OK) {
            const char *alias = NULL;
            if (!by_id) {
                const int a = pas_index_find_alias(&loaded.index, text);
                if (a < 0)
                    status = PAS_NOT_FOUND;
                else {
                    pas_copy(id, loaded.index.aliases[a].package, PAS_DIGEST_BYTES);
                    alias = loaded.index.aliases[a].name;
                }
            } else if (pas_index_find_package(&loaded.index, id) < 0) {
                status = PAS_NOT_FOUND;
            }
            struct LoadedManifest manifest;
            if (status == PAS_OK)
                status = load_manifest(catalog, id, &manifest);
            if (status == PAS_OK) {
                int package = pas_index_find_package(&loaded.index, id);
                status = package < 0 ? PAS_NOT_FOUND :
                         build_lease(&loaded.index, NULL, &loaded.index.packages[package], alias,
                                     &manifest.manifest, &lease);
                free_manifest(&manifest);
            }
        }
        free_loaded(&loaded);
        ReleaseSemaphore(&catalog_lock);
    }
    if (status != PAS_OK)
        return status;

    /* Quick check and optional verification, without the catalog lock. */
    APTR quiet = quiet_begin();
    for (ULONG i = 0; i < lease->file_count; ++i) {
        struct LeaseFile *f = &lease->files[i];
        if (f->path)
            f->availability = quick_check((const char *)f->path, f->recorded_size, &f->recorded);
    }
    if (flags & PAS_RESOLVE_VERIFY) {
        for (ULONG i = 0; i < lease->file_count; ++i)
            verify_file(&lease->files[i], progress, i, lease->file_count, &status);
        if (status == PAS_OK) {
#ifdef PAS_CONVENTIONAL_SQLITE
            if (catalog->conventional)
                status = sql_record_verification(lease);
            else
#endif
                record_verification(catalog, lease);
        }
    }
    quiet_end(quiet);

    lease->flags = flags;
    if (status == PAS_OK && !(flags & PAS_RESOLVE_ANY_STATE))
        status = lease_status(lease);
    if (status != PAS_OK) {
        free_lease_snapshot(lease);
        return status;
    }
    count_object(1);
    *result = lease;
    return PAS_OK;
}

LONG PasResolve(struct PasCatalog *catalog, CONST_STRPTR name, ULONG flags, struct Hook *progress,
                struct PasLease **result)
{
    return resolve_placement(catalog, name, NULL, flags, progress, result);
}

LONG PasResolveAt(struct PasCatalog *catalog, CONST_STRPTR name, const struct PasPlacementId *placement,
                  ULONG flags, struct Hook *progress, struct PasLease **result)
{
    if (!placement) {
        if (result)
            *result = NULL;
        return PAS_INVALID;
    }
    return resolve_placement(catalog, name, placement, flags, progress, result);
}

#ifdef PAS_CONVENTIONAL_SQLITE
static int collect_public_placement(const uint8_t *id, void *context)
{
    struct PasPlacements *result = context;
    if (result->count == PAS_PLACEMENTS_MAX)
        return 1;
    pas_copy(result->ids[result->count++].digest, id, PAS_DIGEST_BYTES);
    return 0;
}

static LONG sql_access_placement(struct PasCatalog *catalog, CONST_STRPTR name,
                                 const struct PasPlacementId *placement, struct PasPlacements *result)
{
    if (!catalog->root[0] || !name)
        return PAS_INVALID;
    struct pas_sql_package *row = AllocVec(sizeof(*row), MEMF_ANY);
    if (!row)
        return PAS_NO_MEMORY;
    struct SqlCatalogSession session;
    LONG status = sql_begin(&session);
    if (status == PAS_OK) {
        sqlite3 *db;
        status = sql_open_root(catalog->root, placement != NULL, FALSE, &db);
        if (status == PAS_OK)
            status = pas_sql_resolve(db, (const char *)name, placement ? placement->digest : NULL, row);
        if (status == PAS_OK && result) {
            status = pas_sql_visit_placements(db, row->id, collect_public_placement, result);
            if (status == PAS_CANCELED)
                status = PAS_LIMIT;
        }
        if (status == PAS_OK && placement) {
            BOOL missing = FALSE;
            for (unsigned i = 0; i < row->parsed.file_count; ++i) {
                const struct pas_location_rec *location = &row->locations[i];
                ULONG available = quick_check(location->path, location->size, &location->date);
                if (available == PAS_AVAIL_OFFLINE) {
                    status = PAS_UNAVAILABLE;
                    break;
                }
                if (available == PAS_AVAIL_MISSING)
                    missing = TRUE;
            }
            if (status == PAS_OK)
                status = missing ? pas_sql_forget_placement(db, row->id, placement->digest) : PAS_INVALID;
        }
        sqlite3_close(db);
        sql_end(&session);
    }
    FreeVec(row);
    return status;
}
#endif

LONG PasGetPlacements(struct PasCatalog *catalog, CONST_STRPTR name, struct PasPlacements *result)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !result ||
        result->size < sizeof(*result) || !is_process())
        return PAS_INVALID;
    result->count = 0;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional)
        return sql_access_placement(catalog, name, NULL, result);
#endif
    (void)name;
    return PAS_UNSUPPORTED;
}

LONG PasForgetMissingPlacement(struct PasCatalog *catalog, CONST_STRPTR name,
                               const struct PasPlacementId *placement)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !placement || !is_process())
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional)
        return sql_access_placement(catalog, name, placement, NULL);
#endif
    (void)name;
    return PAS_UNSUPPORTED;
}

#ifdef PAS_CONVENTIONAL_SQLITE
static const char *discovered_format(const char *name)
{
    const char *suffix = NULL;
    for (const char *p = name; *p; ++p) {
        if (*p == '.')
            suffix = p + 1;
    }
    if (suffix && !pas_alias_compare(suffix, "gguf"))
        return "gguf";
    if (suffix && !pas_alias_compare(suffix, "onnx"))
        return "onnx";
    if (suffix && !pas_alias_compare(suffix, "ort"))
        return "ort";
    return NULL;
}

static LONG discover_directory(const char *path, struct Hook *visitor, unsigned depth)
{
    /* Bound path storage and the native stack even on cyclic or deeply
       nested directory trees. DOS links are never traversed. */
    if (depth >= 16)
        return PAS_LIMIT;
    BPTR dir = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!dir)
        return PAS_UNAVAILABLE;
    struct FileInfoBlock *info = AllocDosObject(DOS_FIB, NULL);
    LONG status = info ? PAS_OK : PAS_NO_MEMORY;
    if (info && (!Examine(dir, info) || info->fib_DirEntryType <= 0))
        status = PAS_IO;
    char *child = status == PAS_OK ? AllocVec(PATH_BYTES, MEMF_ANY) : NULL;
    if (status == PAS_OK && !child)
        status = PAS_NO_MEMORY;
    while (status == PAS_OK && ExNext(dir, info)) {
        const char *name = (const char *)info->fib_FileName;
        if (!depth && !pas_alias_compare(name, "Passarela"))
            continue;
        if (info->fib_DirEntryType == ST_USERDIR) {
            status = join(child, path, name, NULL);
            if (status == PAS_OK)
                status = discover_directory(child, visitor, depth + 1);
        } else if (info->fib_DirEntryType == ST_FILE) {
            const char *format = discovered_format(name);
            if (!format)
                continue;
            status = join(child, path, name, NULL);
            if (status == PAS_OK) {
                struct PasDiscoveredFile candidate = {sizeof(candidate), (CONST_STRPTR)child,
                                                       (CONST_STRPTR)format};
                if (CallHookPkt(visitor, NULL, &candidate))
                    status = PAS_CANCELED;
            }
        }
    }
    if (status == PAS_OK && IoErr() != ERROR_NO_MORE_ENTRIES)
        status = PAS_IO;
    FreeVec(child);
    if (info)
        FreeDosObject(DOS_FIB, info);
    UnLock(dir);
    return status;
}
#endif

LONG PasDiscoverConventional(struct PasCatalog *catalog, struct Hook *visitor)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !visitor || !is_process())
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        struct PasModelRoots *roots = AllocVec(sizeof(*roots), MEMF_ANY);
        if (!roots)
            return PAS_NO_MEMORY;
        LONG status = sql_roots(catalog, roots);
        APTR quiet = quiet_begin();
        for (ULONG i = 0; status == PAS_OK && i < roots->count; ++i) {
            if (roots->roots[i].status == PAS_OK)
                status = discover_directory((const char *)roots->roots[i].path, visitor, 0);
        }
        quiet_end(quiet);
        FreeVec(roots);
        return status;
    }
#endif
    return PAS_UNSUPPORTED;
}

#ifdef PAS_CONVENTIONAL_SQLITE
static BOOL path_leased(const char *path)
{
    BOOL leased = FALSE;
    /* Path strings are immutable for the lifetime of a snapshot. Do not
       perform DOS I/O while traversing its registration list. */
    Forbid();
    for (struct PasLease *lease = active_leases; lease && !leased; lease = lease->active_next)
        for (ULONG i = 0; i < lease->file_count && !leased; ++i)
            leased = lease->files[i].path &&
                     !pas_alias_compare(path, (const char *)lease->files[i].path);
    Permit();
    return leased;
}

static LONG shared_in_catalogs(const struct PasModelRoots *roots, const char *local_root,
                               sqlite3 *local, const char *path, const uint8_t *package,
                               const uint8_t *placement)
{
    LONG status = local ? pas_sql_check_shared(local, path, package, placement) : PAS_OK;
    for (ULONG i = 0; status == PAS_OK && i < roots->count; ++i) {
        const struct PasModelRoot *root = &roots->roots[i];
        if (root->status != PAS_OK)
            return PAS_UNAVAILABLE;
        if (local_root && !pas_alias_compare(local_root, (const char *)root->path))
            continue;
        sqlite3 *db;
        status = sql_open_root((const char *)root->path, FALSE, FALSE, &db);
        if (status == PAS_OK)
            status = pas_sql_check_shared(db, path, NULL, NULL);
        else if (status == PAS_NOT_FOUND)
            status = PAS_OK;
        sqlite3_close(db);
    }
    return status;
}

static BOOL is_discoverable_path(const struct PasModelRoots *roots, const char *path)
{
    char prefix[PATH_BYTES];
    const size_t length = text_length(path);
    for (ULONG i = 0; i < roots->count; ++i) {
        const struct PasModelRoot *root = &roots->roots[i];
        size_t bytes = text_length((const char *)root->path);
        if (root->status != PAS_OK || !bytes || bytes >= length)
            continue;
        pas_copy(prefix, path, bytes);
        prefix[bytes] = 0;
        if (pas_alias_compare(prefix, (const char *)root->path))
            continue;
        if (prefix[bytes - 1] != ':' && prefix[bytes - 1] != '/' && path[bytes++] != '/')
            continue;
        const char *relative = path + bytes;
        size_t part = 0;
        while (relative[part] && relative[part] != '/')
            ++part;
        if (part == 9) {
            pas_copy(prefix, relative, part);
            prefix[part] = 0;
            if (!pas_alias_compare(prefix, "Passarela"))
                continue;
        }
        return TRUE;
    }
    return FALSE;
}

static LONG delete_file_synced(const char *path)
{
    if (pas_sync_parent_volume(path))
        return PAS_IO;
    if (!DeleteFile((CONST_STRPTR)path))
        return PAS_IO;
    return pas_sync_parent_volume(path) ? PAS_IO : PAS_OK;
}
#endif

LONG PasDeletePlacement(struct PasCatalog *catalog, const struct PasPackageId *package,
                        const struct PasPlacementId *placement)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !package || !placement || !is_process())
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        if (!catalog->root[0])
            return PAS_INVALID;
        struct PasModelRoots *roots = AllocVec(sizeof(*roots), MEMF_ANY);
        struct pas_sql_package *row = AllocVec(sizeof(*row), MEMF_ANY);
        LONG status = roots && row ? PasGetModelRoots(roots) : PAS_NO_MEMORY;
        struct SqlCatalogSession session;
        if (status == PAS_OK && (status = sql_begin(&session)) == PAS_OK) {
            sqlite3 *db;
            status = sql_open_root(catalog->root, TRUE, FALSE, &db);
            char id[PAS_DIGEST_HEX + 1];
            pas_hex_encode(package->digest, id);
            if (status == PAS_OK)
                status = pas_sql_resolve(db, id, placement->digest, row);
            BOOL remove[PAS_MANIFEST_MAX_FILES] = {0};
            for (unsigned i = 0; status == PAS_OK && i < row->parsed.file_count; ++i) {
                const struct pas_location_rec *file = &row->locations[i];
                if (path_leased(file->path)) {
                    status = PAS_BUSY;
                    break;
                }
                ULONG availability = quick_check(file->path, file->size, &file->date);
                if (availability == PAS_AVAIL_MISSING)
                    continue;
                if (availability != PAS_AVAIL_UNCHANGED) {
                    status = availability == PAS_AVAIL_OFFLINE ? PAS_UNAVAILABLE : PAS_MODIFIED;
                    break;
                }
                LONG shared = shared_in_catalogs(roots, catalog->root, db, file->path,
                                                package->digest, placement->digest);
                if (shared != PAS_OK && shared != PAS_EXISTS) {
                    status = shared;
                    break;
                }
                remove[i] = shared == PAS_OK;
                for (unsigned j = 0; remove[i] && j < i; ++j)
                    if (!pas_alias_compare(row->paths[j], file->path))
                        remove[i] = FALSE;
                if (remove[i] && pas_sync_parent_volume(file->path))
                    status = PAS_IO;
            }
            /* Catalog references remain recoverable on a partial DOS failure.
               REFRESH observes any files already removed. */
            for (unsigned i = 0; status == PAS_OK && i < row->parsed.file_count; ++i)
                if (remove[i])
                    status = delete_file_synced(row->paths[i]);
            if (status == PAS_OK)
                status = pas_sql_forget_placement(db, package->digest, placement->digest);
            sqlite3_close(db);
            sql_end(&session);
        }
        FreeVec(roots);
        FreeVec(row);
        return status;
    }
#endif
    return PAS_UNSUPPORTED;
}

LONG PasDeleteDiscovered(struct PasCatalog *catalog, CONST_STRPTR path)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !path || !is_process())
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (catalog->conventional) {
        if (!pas_valid_path((const char *)path) || !discovered_format((const char *)FilePart(path)))
            return PAS_INVALID;
        struct PasModelRoots *roots = AllocVec(sizeof(*roots), MEMF_ANY);
        if (!roots)
            return PAS_NO_MEMORY;
        LONG status = PasGetModelRoots(roots);
        struct SqlCatalogSession session;
        if (status == PAS_OK && (status = sql_begin(&session)) == PAS_OK) {
            struct FileState state;
            BPTR file = 0;
            ULONG availability;
            status = open_examined((const char *)path, &state, &file, &availability);
            if (file)
                Close(file);
            if (status == PAS_OK && (pas_alias_compare((const char *)path, state.path) ||
                                     !is_discoverable_path(roots, state.path)))
                status = PAS_INVALID;
            if (status == PAS_OK && path_leased(state.path))
                status = PAS_BUSY;
            if (status == PAS_OK)
                status = shared_in_catalogs(roots, NULL, NULL, state.path, NULL, NULL);
            if (status == PAS_OK)
                status = delete_file_synced(state.path);
            sql_end(&session);
        }
        FreeVec(roots);
        return status;
    }
#endif
    return PAS_UNSUPPORTED;
}

LONG PasGetLeaseOrigin(struct PasLease *lease, struct PasLeaseOrigin *origin)
{
    if (!lease || lease->magic != LEASE_MAGIC || !origin || origin->size < sizeof(*origin))
        return PAS_INVALID;
#ifdef PAS_CONVENTIONAL_SQLITE
    if (lease->catalog_root[0]) {
        origin->root = (CONST_STRPTR)lease->catalog_root;
        pas_copy(origin->placement.digest, lease->placement, PAS_DIGEST_BYTES);
        return PAS_OK;
    }
#endif
    return PAS_UNSUPPORTED;
}

LONG PasGetPackageInfo(struct PasLease *lease, struct PasPackageInfo *info)
{
    if (!lease || lease->magic != LEASE_MAGIC || !info || info->size < sizeof(*info))
        return PAS_INVALID;
    info->id = lease->id;
    info->alias = lease->alias;
    info->modality = lease->modality;
    info->modality_evidence = lease->modality_evidence;
    info->license = lease->license;
    info->license_evidence = lease->license_evidence;
    info->provenance = lease->provenance;
    info->source = lease->source;
    info->registered = lease->registered;
    info->file_count = lease->file_count;
    info->total_bytes = lease->total;
    return PAS_OK;
}

LONG PasGetFileInfo(struct PasLease *lease, ULONG index, struct PasFileInfo *info)
{
    if (!lease || lease->magic != LEASE_MAGIC || !info || info->size < sizeof(*info))
        return PAS_INVALID;
    if (index >= lease->file_count)
        return PAS_NOT_FOUND;
    const struct LeaseFile *f = &lease->files[index];
    info->name = f->name;
    info->role = f->role;
    info->format = f->format;
    info->format_evidence = f->format_evidence;
    info->bytes = f->bytes;
    pas_copy(info->sha256, f->sha256, PAS_DIGEST_BYTES);
    info->path = f->path;
    info->availability = f->availability;
    info->integrity = f->integrity;
    info->last_integrity = f->last_integrity;
    info->last_verified = f->last_verified;
    return PAS_OK;
}

LONG PasGetLeaseStatus(struct PasLease *lease)
{
    if (!lease || lease->magic != LEASE_MAGIC)
        return PAS_INVALID;
    return lease_status(lease);
}

/* The lease holds the file for the caller; the engine reads it at its
 * leased path. No catalog lock is held while the engine is asked (D7). */
LONG PasAssess(struct PasLease *lease, ULONG index, const struct TagItem *tags,
               struct PasAssessment *assessment)
{
    /* No tags are defined yet. */
    if (!lease || lease->magic != LEASE_MAGIC || !assessment ||
        assessment->size < sizeof(*assessment) || (tags && tags->ti_Tag != TAG_DONE))
        return PAS_INVALID;
    if (index >= lease->file_count)
        return PAS_NOT_FOUND;
    const struct LeaseFile *f = &lease->files[index];
    return pas_engine_assess(f->path, f->format, assessment);
}

LONG PasReleaseLease(struct PasLease *lease)
{
    if (!lease || lease->magic != LEASE_MAGIC)
        return PAS_INVALID;
    lease->magic = 0;
    free_lease_snapshot(lease);
    count_object(-1);
    return PAS_OK;
}

CONST_STRPTR PasStatusText(LONG status)
{
    static const char *const texts[] = {
        "ok", "invalid argument", "out of memory", "not found", "alias names another package",
        "malformed catalog data", "unsupported catalog version", "input/output error",
        "canceled", "catalog format limit exceeded", "unavailable", "file modified",
        "integrity mismatch", "busy", "file system cannot report this file's size",
        "execution engine refused the model", "ambiguous model reference"};
    if (status < 0 || status >= (LONG)(sizeof(texts) / sizeof(texts[0])))
        return (CONST_STRPTR) "unknown status";
    return (CONST_STRPTR)texts[status];
}
