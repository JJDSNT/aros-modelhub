/* modelhub.library (ISSUE-0001 E1): catalog of local model packages.
 *
 * Disk layout under the catalog root (MODELHUB: by default):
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

#include <libraries/modelhub.h>

#include "../core/core.h"

#define CATALOG_MAGIC 0x4d484341 /* MHCA */
#define LEASE_MAGIC 0x4d484c45   /* MHLE */
#define ENUM_MAGIC 0x4d48454e    /* MHEN */
#define CHUNK (64 * 1024)
#define PATH_BYTES (MH_PATH_MAX + 1)
#define INDEX_CANDIDATES 8

static const char source_kind[] = "local-reference";

struct MhCatalog {
    ULONG magic;
    char root[PATH_BYTES];
};

struct LeaseFile {
    STRPTR name, role, format, path;
    ULONG format_evidence;
    UQUAD bytes;
    UBYTE sha256[MH_DIGEST_BYTES];
    ULONG availability, integrity, last_integrity;
    struct DateStamp last_verified;
    struct mh_date recorded; /* datestamp recorded for the quick check */
    UQUAD recorded_size;
};

struct MhLease {
    ULONG magic;
    struct MhPackageId id;
    STRPTR alias, modality, license, provenance, source;
    ULONG modality_evidence, license_evidence;
    struct DateStamp registered;
    ULONG file_count;
    UQUAD total;
    ULONG flags; /* MhResolve flags this lease was resolved with */
    struct LeaseFile *files;
    char *strings, *strings_end;
};

struct EnumEntry {
    struct MhPackageId id;
    STRPTR alias;
};

struct MhEnumeration {
    ULONG magic;
    ULONG count;
    struct EnumEntry *entries;
};

static struct SignalSemaphore catalog_lock;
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

static const struct mh_alloc allocator = {core_alloc, core_free, NULL};

static size_t text_length(const char *text)
{
    return mh_strnlen(text, (size_t)-1);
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

static void to_date(const struct DateStamp *d, struct mh_date *out)
{
    out->days = (uint32_t)d->ds_Days;
    out->minute = (uint32_t)d->ds_Minute;
    out->tick = (uint32_t)d->ds_Tick;
}

static void from_date(const struct mh_date *d, struct DateStamp *out)
{
    out->ds_Days = d->days;
    out->ds_Minute = d->minute;
    out->ds_Tick = d->tick;
}

static int same_date(const struct mh_date *a, const struct mh_date *b)
{
    return a->days == b->days && a->minute == b->minute && a->tick == b->tick;
}

static void now(struct mh_date *out)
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
        return MH_LIMIT;
    return MH_OK;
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
        return MH_AVAIL_OFFLINE;
    default:
        return volume_absent(path) ? MH_AVAIL_OFFLINE : MH_AVAIL_MISSING;
    }
}

/* Reads a whole file of at most limit bytes into a NUL-terminated buffer. */
static LONG read_file(const char *path, ULONG limit, char **text, ULONG *length)
{
    *text = NULL;
    *length = 0;
    BPTR file = Open((CONST_STRPTR)path, MODE_OLDFILE);
    if (!file)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? MH_NOT_FOUND : MH_IO;
    LONG status = MH_OK;
    const QUAD size = GetFileSize64(file);
    if (size < 0)
        status = MH_IO;
    else if ((UQUAD)size > limit)
        status = MH_LIMIT;
    char *buffer = status == MH_OK ? AllocVec((ULONG)size + 1, MEMF_ANY) : NULL;
    if (status == MH_OK && !buffer)
        status = MH_NO_MEMORY;
    ULONG done = 0;
    while (status == MH_OK && done < (ULONG)size) {
        const LONG got = Read(file, buffer + done, (ULONG)size - done);
        if (got <= 0)
            status = MH_IO;
        else
            done += (ULONG)got;
    }
    Close(file);
    if (status != MH_OK) {
        FreeVec(buffer);
        return status;
    }
    buffer[done] = 0;
    *text = buffer;
    *length = done;
    return MH_OK;
}

static LONG write_file(const char *path, const char *text, ULONG length)
{
    BPTR file = Open((CONST_STRPTR)path, MODE_NEWFILE);
    if (!file)
        return MH_IO;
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
        return MH_IO;
    }
    return MH_OK;
}

static LONG make_directories(const struct MhCatalog *catalog)
{
    char path[PATH_BYTES];
    const char *parts[] = {"Catalog", "Packages"};
    for (int depth = 1; depth <= 2; ++depth) {
        if (join(path, catalog->root, parts[0], depth == 2 ? parts[1] : NULL) != MH_OK)
            return MH_LIMIT;
        BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
        if (!lock)
            lock = CreateDir((CONST_STRPTR)path);
        if (!lock)
            return MH_IO;
        UnLock(lock);
    }
    return MH_OK;
}

/* ---- index generations ------------------------------------------------- */

struct LoadedIndex {
    struct mh_index index;
    char *text;               /* index strings point into it */
    UQUAD highest_seen;       /* highest generation number present, valid or not */
};

static void free_loaded(struct LoadedIndex *loaded)
{
    mh_index_free(&loaded->index, &allocator);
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
static LONG list_generations(const struct MhCatalog *catalog, UQUAD *numbers, ULONG *count,
                             UQUAD *highest)
{
    char path[PATH_BYTES];
    *count = 0;
    *highest = 0;
    if (join(path, catalog->root, "Catalog", NULL) != MH_OK)
        return MH_LIMIT;
    BPTR dir = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!dir)
        return IoErr() == ERROR_OBJECT_NOT_FOUND ? MH_OK : MH_UNAVAILABLE;
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (!fib) {
        UnLock(dir);
        return MH_NO_MEMORY;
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
    return error == ERROR_NO_MORE_ENTRIES ? MH_OK : MH_IO;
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
static LONG load_index(const struct MhCatalog *catalog, struct LoadedIndex *loaded)
{
    UQUAD numbers[INDEX_CANDIDATES];
    ULONG count;
    mh_index_init(&loaded->index);
    loaded->text = NULL;
    LONG status = list_generations(catalog, numbers, &count, &loaded->highest_seen);
    if (status != MH_OK)
        return status;
    if (!count)
        return MH_OK;
    status = MH_MALFORMED;
    for (ULONG i = 0; i < count; ++i) {
        char name[32], path[PATH_BYTES];
        generation_name(name, numbers[i]);
        if (join(path, catalog->root, "Catalog", name) != MH_OK)
            return MH_LIMIT;
        char *text;
        ULONG length;
        status = read_file(path, MH_INDEX_MAX_BYTES, &text, &length);
        if (status == MH_OK)
            status = mh_index_parse(text, length, &allocator, &loaded->index);
        if (status == MH_OK && loaded->index.generation != numbers[i]) {
            mh_index_free(&loaded->index, &allocator);
            status = MH_MALFORMED;
        }
        if (status == MH_OK) {
            loaded->text = text;
            return MH_OK;
        }
        FreeVec(text);
        if (status != MH_MALFORMED && status != MH_LIMIT && status != MH_NOT_FOUND)
            return status;
    }
    return MH_MALFORMED;
}

/* Writes index as a new generation, reads it back, then removes the
 * generations other than it and keep. */
static LONG store_index(const struct MhCatalog *catalog, struct mh_index *index,
                        UQUAD highest_seen, UQUAD keep)
{
    if (index->generation <= highest_seen) {
        if (highest_seen == UINT64_MAX)
            return MH_LIMIT;
        index->generation = highest_seen + 1;
    }
    const size_t length = mh_index_write(index, NULL, 0);
    if (!length)
        return MH_INVALID;
    if (length > MH_INDEX_MAX_BYTES)
        return MH_LIMIT;
    char *text = AllocVec(length, MEMF_ANY);
    if (!text)
        return MH_NO_MEMORY;
    mh_index_write(index, text, length);
    char name[32], path[PATH_BYTES];
    generation_name(name, index->generation);
    LONG status = make_directories(catalog);
    if (status == MH_OK)
        status = join(path, catalog->root, "Catalog", name);
    if (status == MH_OK)
        status = write_file(path, text, (ULONG)length);
    if (status == MH_OK) {
        char *back;
        ULONG back_length;
        status = read_file(path, MH_INDEX_MAX_BYTES, &back, &back_length);
        if (status == MH_OK) {
            ULONG i = 0;
            if (back_length != length)
                status = MH_IO;
            while (status == MH_OK && i < back_length && back[i] == text[i])
                ++i;
            if (status == MH_OK && i != back_length)
                status = MH_IO;
            FreeVec(back);
        }
        if (status != MH_OK)
            DeleteFile((CONST_STRPTR)path);
    }
    FreeVec(text);
    if (status != MH_OK)
        return status;

    /* Remove other generations: older ones, and invalid leftovers. */
    UQUAD numbers[INDEX_CANDIDATES], highest;
    ULONG count;
    if (list_generations(catalog, numbers, &count, &highest) == MH_OK)
        for (ULONG i = 0; i < count; ++i)
            if (numbers[i] != index->generation && numbers[i] != keep) {
                generation_name(name, numbers[i]);
                if (join(path, catalog->root, "Catalog", name) == MH_OK)
                    DeleteFile((CONST_STRPTR)path);
            }
    return MH_OK;
}

/* ---- manifests --------------------------------------------------------- */

static LONG manifest_path(const struct MhCatalog *catalog, const uint8_t *id, const char *suffix,
                          char *path)
{
    char name[MH_DIGEST_HEX + 16];
    mh_hex_encode(id, name);
    for (int i = 0; suffix[i]; ++i) {
        name[MH_DIGEST_HEX + i] = suffix[i];
        name[MH_DIGEST_HEX + i + 1] = 0;
    }
    return join(path, catalog->root, "Catalog/Packages", name);
}

struct LoadedManifest {
    struct mh_manifest manifest;
    struct mh_file *files;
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
static LONG load_manifest(const struct MhCatalog *catalog, const uint8_t *id,
                          struct LoadedManifest *loaded)
{
    char path[PATH_BYTES];
    ULONG length;
    uint8_t digest[MH_DIGEST_BYTES];
    loaded->files = NULL;
    loaded->text = NULL;
    LONG status = manifest_path(catalog, id, ".manifest", path);
    if (status == MH_OK)
        status = read_file(path, MH_MANIFEST_MAX_BYTES, &loaded->text, &length);
    if (status == MH_NOT_FOUND)
        status = MH_MALFORMED; /* the index names a package whose manifest is gone */
    if (status != MH_OK)
        return status;
    if (mh_sha256(loaded->text, length, digest) != 0 || mh_digest_compare(digest, id)) {
        free_manifest(loaded);
        return MH_MALFORMED;
    }
    loaded->files = AllocVec(sizeof(struct mh_file) * MH_MANIFEST_MAX_FILES, MEMF_ANY | MEMF_CLEAR);
    if (!loaded->files) {
        free_manifest(loaded);
        return MH_NO_MEMORY;
    }
    status = mh_manifest_parse(loaded->text, length, &loaded->manifest, loaded->files);
    if (status != MH_OK)
        free_manifest(loaded);
    return status;
}

/* Publishes a manifest: written under a temporary name, then renamed. An
 * existing valid copy is kept; an invalid one is replaced. */
static LONG store_manifest(const struct MhCatalog *catalog, const uint8_t *id, const char *text,
                           ULONG length)
{
    struct LoadedManifest existing;
    if (load_manifest(catalog, id, &existing) == MH_OK) {
        free_manifest(&existing);
        return MH_OK;
    }
    char final_path[PATH_BYTES], temporary[PATH_BYTES];
    LONG status = make_directories(catalog);
    if (status == MH_OK)
        status = manifest_path(catalog, id, ".manifest", final_path);
    if (status == MH_OK)
        status = manifest_path(catalog, id, ".tmp", temporary);
    if (status == MH_OK)
        status = write_file(temporary, text, length);
    if (status != MH_OK)
        return status;
    DeleteFile((CONST_STRPTR)final_path);
    if (!Rename((CONST_STRPTR)temporary, (CONST_STRPTR)final_path)) {
        DeleteFile((CONST_STRPTR)temporary);
        return MH_IO;
    }
    struct LoadedManifest check;
    status = load_manifest(catalog, id, &check);
    if (status == MH_OK)
        free_manifest(&check);
    return status == MH_OK ? MH_OK : MH_IO;
}

/* Removes temporaries left by an interrupted publication. Called with the
 * catalog lock held exclusively, so no publication is in progress. */
static void remove_temporaries(const struct MhCatalog *catalog)
{
    char path[PATH_BYTES], file[PATH_BYTES];
    if (join(path, catalog->root, "Catalog/Packages", NULL) != MH_OK)
        return;
    BPTR dir = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!dir)
        return;
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(dir, fib)) {
        /* Collect names first: deleting while scanning disturbs ExNext. */
        char names[8][MH_DIGEST_HEX + 8];
        ULONG found, deleted;
        do {
            found = deleted = 0;
            while (found < 8 && ExNext(dir, fib)) {
                const char *name = (const char *)fib->fib_FileName;
                const size_t n = text_length(name);
                if (fib->fib_DirEntryType < 0 && n == MH_DIGEST_HEX + 4 &&
                    name[n - 4] == '.' && name[n - 3] == 't' && name[n - 2] == 'm' &&
                    name[n - 1] == 'p') {
                    mh_copy(names[found], name, n + 1);
                    ++found;
                }
            }
            for (ULONG i = 0; i < found; ++i)
                if (join(file, path, names[i], NULL) == MH_OK && DeleteFile((CONST_STRPTR)file))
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
    struct mh_date date;
    uint8_t head[8];
    ULONG head_bytes;
};

/* Opens path, records canonical name, size and date. */
static LONG open_examined(const char *path, struct FileState *state, BPTR *result,
                          ULONG *availability)
{
    *result = BNULL;
    *availability = MH_AVAIL_MISSING;
    BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!lock) {
        *availability = unavailable_kind(IoErr(), path);
        return MH_UNAVAILABLE;
    }
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (!fib) {
        UnLock(lock);
        return MH_NO_MEMORY;
    }
    LONG status = MH_OK;
    if (!Examine(lock, fib))
        status = MH_IO;
    else if (fib->fib_DirEntryType >= 0)
        status = MH_UNAVAILABLE; /* a directory is not a model file */
    else if (!NameFromLock(lock, (STRPTR)state->path, PATH_BYTES))
        status = IoErr() == ERROR_LINE_TOO_LONG ? MH_LIMIT : MH_IO;
    else
        to_date(&fib->fib_Date, &state->date);
    FreeDosObject(DOS_FIB, fib);
    if (status != MH_OK) {
        UnLock(lock);
        return status;
    }
    BPTR file = OpenFromLock(lock);
    if (!file) {
        *availability = unavailable_kind(IoErr(), path);
        UnLock(lock);
        return MH_UNAVAILABLE;
    }
    const QUAD size = GetFileSize64(file);
    if (size < 0) {
        Close(file);
        return MH_IO;
    }
    state->size = (UQUAD)size;
    *result = file;
    *availability = MH_AVAIL_UNCHANGED;
    return MH_OK;
}

static ULONG quick_check(const char *path, UQUAD size, const struct mh_date *date)
{
    struct FileState state;
    BPTR file;
    ULONG availability;
    if (open_examined(path, &state, &file, &availability) != MH_OK)
        return availability == MH_AVAIL_UNCHANGED ? MH_AVAIL_MISSING : availability;
    Close(file);
    return state.size == size && same_date(&state.date, date) ? MH_AVAIL_UNCHANGED
                                                              : MH_AVAIL_MODIFIED;
}

static int report(struct Hook *hook, struct MhProgress *progress)
{
    return hook && CallHookPkt(hook, NULL, progress) != 0;
}

/* Hashes an open file in bounded chunks. The file must keep the size and
 * date seen when it was opened, or the result is MH_MODIFIED. */
static LONG hash_open_file(BPTR file, struct FileState *state, struct Hook *hook,
                           ULONG index, ULONG count, uint8_t digest[MH_DIGEST_BYTES])
{
    char *buffer = AllocVec(CHUNK, MEMF_ANY);
    if (!buffer)
        return MH_NO_MEMORY;
    mh_sha256_ctx ctx;
    struct MhProgress progress = {sizeof(progress), index, count, 0, state->size};
    LONG status = mh_sha256_init(&ctx) ? MH_IO : MH_OK;
    state->head_bytes = 0;
    if (status == MH_OK && report(hook, &progress))
        status = MH_CANCELED;
    while (status == MH_OK) {
        const LONG got = Read(file, buffer, CHUNK);
        if (got < 0) {
            status = MH_IO;
            break;
        }
        if (!got)
            break;
        while (state->head_bytes < sizeof(state->head) && state->head_bytes < (ULONG)got + progress.done) {
            state->head[state->head_bytes] = (uint8_t)buffer[state->head_bytes - progress.done];
            ++state->head_bytes;
        }
        if (mh_sha256_update(&ctx, buffer, (size_t)got))
            status = MH_IO;
        progress.done += (UQUAD)got;
        if (progress.done <= state->size && report(hook, &progress))
            status = MH_CANCELED;
    }
    if (mh_sha256_final(&ctx, digest) && status == MH_OK)
        status = MH_IO;
    mh_sha256_free(&ctx);
    FreeVec(buffer);
    /* More bytes than the reported size, by whole multiples of 4 GiB: the
     * file system reports the size modulo 2^32 (hosted emul-handler, found
     * 2026-12-13). Such a volume is not large-file capable. */
    if (status == MH_OK && progress.done > state->size &&
        (progress.done - state->size) % ((UQUAD)1 << 32) == 0)
        status = MH_LARGE_FILE;
    else if (status == MH_OK && progress.done != state->size)
        status = MH_MODIFIED;
    if (status == MH_OK) {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        struct mh_date after;
        if (!fib || !ExamineFH(file, fib))
            status = MH_IO;
        else {
            to_date(&fib->fib_Date, &after);
            if (!same_date(&after, &state->date) || GetFileSize64(file) != (QUAD)state->size)
                status = MH_MODIFIED;
        }
        if (fib)
            FreeDosObject(DOS_FIB, fib);
    }
    return status;
}

/* ---- public functions --------------------------------------------------- */

LONG MhOpenCatalog(const struct TagItem *tags, struct MhCatalog **result)
{
    if (!result)
        return MH_INVALID;
    *result = NULL;
    if (!is_process())
        return MH_INVALID;
    const char *root = (const char *)GetTagData(MHA_Root, (IPTR)"MODELHUB:", (struct TagItem *)tags);
    if (!mh_valid_path(root))
        return MH_INVALID;
    struct MhCatalog *catalog = AllocVec(sizeof(*catalog), MEMF_ANY | MEMF_CLEAR);
    if (!catalog)
        return MH_NO_MEMORY;
    mh_copy(catalog->root, root, text_length(root) + 1);
    APTR quiet = quiet_begin();
    BPTR lock = Lock((CONST_STRPTR)catalog->root, SHARED_LOCK);
    quiet_end(quiet);
    if (!lock) {
        FreeVec(catalog);
        return MH_UNAVAILABLE;
    }
    UnLock(lock);
    catalog->magic = CATALOG_MAGIC;
    count_object(1);
    *result = catalog;
    return MH_OK;
}

LONG MhCloseCatalog(struct MhCatalog *catalog)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC)
        return MH_INVALID;
    catalog->magic = 0;
    FreeVec(catalog);
    count_object(-1);
    return MH_OK;
}

static int valid_optional(CONST_STRPTR value)
{
    return !value || mh_valid_value((const char *)value);
}

LONG MhRegister(struct MhCatalog *catalog, const struct MhPackageSpec *spec, struct Hook *progress,
                struct MhPackageId *result)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !spec || !result || !is_process() ||
        spec->size < sizeof(*spec) || !spec->files || !spec->file_count ||
        spec->file_count > MH_MANIFEST_MAX_FILES || !mh_valid_alias((const char *)spec->alias) ||
        !valid_optional(spec->modality) || !valid_optional(spec->license) ||
        !valid_optional(spec->provenance))
        return MH_INVALID;
    const ULONG count = spec->file_count;
    for (ULONG i = 0; i < count; ++i) {
        const struct MhFileSpec *f = &spec->files[i];
        if (f->size < sizeof(*f) || !f->path || !mh_valid_path((const char *)f->path) ||
            (f->role && !mh_valid_token((const char *)f->role)) ||
            (f->format && !mh_valid_token((const char *)f->format)))
            return MH_INVALID;
    }

    struct mh_file *files = AllocVec(sizeof(*files) * count, MEMF_ANY | MEMF_CLEAR);
    struct mh_location_rec *locations = AllocVec(sizeof(*locations) * count, MEMF_ANY | MEMF_CLEAR);
    struct FileState *states = AllocVec(sizeof(*states) * count, MEMF_ANY | MEMF_CLEAR);
    char *text = NULL;
    LONG status = files && locations && states ? MH_OK : MH_NO_MEMORY;
    struct mh_date stamp;
    now(&stamp);

    /* Hash every file without holding the catalog lock. */
    APTR quiet = quiet_begin();
    for (ULONG i = 0; status == MH_OK && i < count; ++i) {
        const struct MhFileSpec *f = &spec->files[i];
        BPTR file;
        ULONG availability;
        status = open_examined((const char *)f->path, &states[i], &file, &availability);
        if (status != MH_OK)
            break;
        status = hash_open_file(file, &states[i], progress, i, count, files[i].sha256);
        Close(file);
        if (status != MH_OK)
            break;
        files[i].name = f->name ? (const char *)f->name : (const char *)FilePart(f->path);
        files[i].role = f->role ? (const char *)f->role : "other";
        files[i].size = states[i].size;
        if (f->format) {
            files[i].format = (const char *)f->format;
            files[i].format_evidence = MH_EVIDENCE_DECLARED;
        } else if ((files[i].format = mh_infer_format(states[i].head, states[i].head_bytes))) {
            files[i].format_evidence = MH_EVIDENCE_INFERRED;
        }
        struct mh_location_rec *l = &locations[i];
        mh_copy(l->artifact, files[i].sha256, MH_DIGEST_BYTES);
        l->size = states[i].size;
        l->date = states[i].date;
        l->integrity = MH_INTEGRITY_VERIFIED; /* hashed just now */
        l->verified = stamp;
        l->path = states[i].path;
    }
    quiet_end(quiet);

    struct mh_manifest manifest = {(const char *)spec->modality, (const char *)spec->license,
                                   (const char *)spec->provenance, count, files};
    struct mh_package_rec package;
    size_t length = 0;
    if (status == MH_OK) {
        length = mh_manifest_write(&manifest, NULL, 0);
        if (!length)
            status = MH_INVALID; /* invalid names, or duplicate names */
        else if (length > MH_MANIFEST_MAX_BYTES)
            status = MH_LIMIT;
    }
    if (status == MH_OK && !(text = AllocVec(length, MEMF_ANY)))
        status = MH_NO_MEMORY;
    if (status == MH_OK) {
        mh_manifest_write(&manifest, text, length);
        if (mh_sha256(text, length, package.id))
            status = MH_IO;
        package.source = source_kind;
        package.registered = stamp;
    }
    if (status == MH_OK) {
        ObtainSemaphore(&catalog_lock);
        remove_temporaries(catalog);
        struct LoadedIndex loaded;
        status = load_index(catalog, &loaded);
        if (status == MH_OK)
            status = store_manifest(catalog, package.id, text, (ULONG)length);
        if (status == MH_OK) {
            struct mh_change change = {&package, (const char *)spec->alias, package.id, 0,
                                       count, locations};
            struct mh_index next;
            status = mh_index_apply(&loaded.index, &change, &allocator, &next);
            if (status == MH_OK) {
                status = store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
                mh_index_free(&next, &allocator);
            }
        }
        free_loaded(&loaded);
        ReleaseSemaphore(&catalog_lock);
    }
    if (status == MH_OK)
        mh_copy(result->digest, package.id, MH_DIGEST_BYTES);
    FreeVec(text);
    FreeVec(states);
    FreeVec(locations);
    FreeVec(files);
    return status;
}

LONG MhSetAlias(struct MhCatalog *catalog, CONST_STRPTR alias, const struct MhPackageId *package,
                ULONG flags)
{
    if (!catalog || catalog->magic != CATALOG_MAGIC || !package || !is_process() ||
        !mh_valid_alias((const char *)alias) || (flags & ~MH_ALIAS_REPLACE))
        return MH_INVALID;
    ObtainSemaphore(&catalog_lock);
    struct LoadedIndex loaded;
    LONG status = load_index(catalog, &loaded);
    if (status == MH_OK) {
        struct mh_change change = {NULL, (const char *)alias, package->digest,
                                   flags & MH_ALIAS_REPLACE ? MH_CHANGE_REPLACE_ALIAS : 0, 0, NULL};
        struct mh_index next;
        status = mh_index_apply(&loaded.index, &change, &allocator, &next);
        if (status == MH_OK) {
            status = store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
            mh_index_free(&next, &allocator);
        }
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
    return status;
}

LONG MhEnumerate(struct MhCatalog *catalog, struct MhEnumeration **result)
{
    if (!result)
        return MH_INVALID;
    *result = NULL;
    if (!catalog || catalog->magic != CATALOG_MAGIC || !is_process())
        return MH_INVALID;
    ObtainSemaphoreShared(&catalog_lock);
    struct LoadedIndex loaded;
    LONG status = load_index(catalog, &loaded);
    struct MhEnumeration *list = NULL;
    if (status == MH_OK) {
        const struct mh_index *x = &loaded.index;
        /* One entry per alias, then one per package that no alias names. */
        ULONG count = x->alias_count, strings = 0;
        for (ULONG i = 0; i < x->alias_count; ++i)
            strings += (ULONG)text_length(x->aliases[i].name) + 1;
        for (ULONG p = 0; p < x->package_count; ++p) {
            ULONG named = 0;
            for (ULONG a = 0; a < x->alias_count && !named; ++a)
                named = !mh_digest_compare(x->aliases[a].package, x->packages[p].id);
            count += !named;
        }
        list = AllocVec(sizeof(*list) + sizeof(struct EnumEntry) * count + strings,
                        MEMF_ANY | MEMF_CLEAR);
        if (!list)
            status = MH_NO_MEMORY;
        else {
            list->magic = ENUM_MAGIC;
            list->entries = (struct EnumEntry *)(list + 1);
            char *text = (char *)(list->entries + count);
            for (ULONG i = 0; i < x->alias_count; ++i) {
                struct EnumEntry *e = &list->entries[list->count++];
                mh_copy(e->id.digest, x->aliases[i].package, MH_DIGEST_BYTES);
                const size_t n = text_length(x->aliases[i].name) + 1;
                mh_copy(text, x->aliases[i].name, n);
                e->alias = (STRPTR)text;
                text += n;
            }
            for (ULONG p = 0; p < x->package_count; ++p) {
                ULONG named = 0;
                for (ULONG a = 0; a < x->alias_count && !named; ++a)
                    named = !mh_digest_compare(x->aliases[a].package, x->packages[p].id);
                if (!named)
                    mh_copy(list->entries[list->count++].id.digest, x->packages[p].id,
                            MH_DIGEST_BYTES);
            }
        }
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
    if (status == MH_OK) {
        count_object(1);
        *result = list;
    }
    return status;
}

LONG MhGetEntry(struct MhEnumeration *list, ULONG index, struct MhEntry *entry)
{
    if (!list || list->magic != ENUM_MAGIC || !entry || entry->size < sizeof(*entry))
        return MH_INVALID;
    if (index >= list->count)
        return MH_NOT_FOUND;
    entry->id = list->entries[index].id;
    entry->alias = list->entries[index].alias;
    return MH_OK;
}

LONG MhFreeEnumeration(struct MhEnumeration *list)
{
    if (!list || list->magic != ENUM_MAGIC)
        return MH_INVALID;
    list->magic = 0;
    FreeVec(list);
    count_object(-1);
    return MH_OK;
}

/* Copies text into the lease's string area. */
static STRPTR lease_text(struct MhLease *lease, const char *text)
{
    if (!text)
        return NULL;
    const size_t n = text_length(text) + 1;
    if ((size_t)(lease->strings_end - lease->strings) < n)
        return NULL; /* sizing error; never write past the lease */
    STRPTR copy = (STRPTR)lease->strings;
    mh_copy(copy, text, n);
    lease->strings += n;
    return copy;
}

static size_t text_bytes(const char *text)
{
    return text ? text_length(text) + 1 : 0;
}

/* Builds a lease from a manifest and the index records. Lock held. */
static LONG build_lease(const struct mh_index *x, const uint8_t *id, const char *alias,
                        const struct LoadedManifest *loaded, struct MhLease **result)
{
    const struct mh_manifest *m = &loaded->manifest;
    const int package = mh_index_find_package(x, id);
    if (package < 0)
        return MH_NOT_FOUND;
    /* Absent values are reported as "unknown": size them as such. */
    static const char unknown[] = "unknown";
    size_t strings = text_bytes(alias) + text_bytes(m->modality ? m->modality : unknown) +
                     text_bytes(m->license ? m->license : unknown) + text_bytes(m->provenance) +
                     text_bytes(x->packages[package].source);
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct mh_file *f = &m->files[i];
        const int l = mh_index_find_location(x, f->sha256);
        strings += text_bytes(f->name) + text_bytes(f->role) +
                   text_bytes(f->format ? f->format : unknown) +
                   (l >= 0 ? text_bytes(x->locations[l].path) : 0);
    }
    const size_t bytes = sizeof(struct MhLease) + sizeof(struct LeaseFile) * m->file_count + strings;
    struct MhLease *lease = AllocVec(bytes, MEMF_ANY | MEMF_CLEAR);
    if (!lease)
        return MH_NO_MEMORY;
    lease->files = (struct LeaseFile *)(lease + 1);
    lease->strings = (char *)(lease->files + m->file_count);
    lease->strings_end = (char *)lease + bytes;
    mh_copy(lease->id.digest, id, MH_DIGEST_BYTES);
    lease->alias = lease_text(lease, alias);
    lease->modality = lease_text(lease, m->modality ? m->modality : unknown);
    lease->modality_evidence = m->modality ? MH_EVIDENCE_DECLARED : MH_EVIDENCE_UNKNOWN;
    lease->license = lease_text(lease, m->license ? m->license : unknown);
    lease->license_evidence = m->license ? MH_EVIDENCE_DECLARED : MH_EVIDENCE_UNKNOWN;
    lease->provenance = lease_text(lease, m->provenance);
    lease->source = lease_text(lease, x->packages[package].source);
    from_date(&x->packages[package].registered, &lease->registered);
    lease->file_count = m->file_count;
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct mh_file *f = &m->files[i];
        struct LeaseFile *out = &lease->files[i];
        const int l = mh_index_find_location(x, f->sha256);
        out->name = lease_text(lease, f->name);
        out->role = lease_text(lease, f->role);
        out->format = lease_text(lease, f->format ? f->format : unknown);
        out->format_evidence = (ULONG)f->format_evidence;
        out->bytes = f->size;
        mh_copy(out->sha256, f->sha256, MH_DIGEST_BYTES);
        out->availability = MH_AVAIL_UNCHECKED;
        out->integrity = MH_INTEGRITY_UNVERIFIED;
        out->last_integrity = MH_INTEGRITY_UNVERIFIED;
        if (l >= 0) {
            const struct mh_location_rec *r = &x->locations[l];
            out->path = lease_text(lease, r->path);
            out->recorded = r->date;
            out->recorded_size = r->size;
            out->last_integrity = (ULONG)r->integrity;
            from_date(&r->verified, &out->last_verified);
        } else {
            out->availability = MH_AVAIL_MISSING;
        }
        lease->total += f->size;
    }
    lease->magic = LEASE_MAGIC;
    *result = lease;
    return MH_OK;
}

/* Rehashes one leased file and records the verification result. */
static void verify_file(struct LeaseFile *f, struct Hook *hook, ULONG index, ULONG count,
                        LONG *status)
{
    struct FileState state;
    BPTR file;
    ULONG availability;
    if (*status != MH_OK || !f->path || open_examined((const char *)f->path, &state, &file,
                                                      &availability) != MH_OK)
        return;
    uint8_t digest[MH_DIGEST_BYTES];
    const LONG hashed = hash_open_file(file, &state, hook, index, count, digest);
    Close(file);
    if (hashed == MH_CANCELED || hashed == MH_NO_MEMORY) {
        *status = hashed;
        return;
    }
    if (hashed == MH_OK && state.size == f->bytes && !mh_digest_compare(digest, f->sha256))
        f->integrity = MH_INTEGRITY_VERIFIED;
    else if (hashed == MH_OK)
        f->integrity = MH_INTEGRITY_MISMATCH;
    if (f->integrity != MH_INTEGRITY_UNVERIFIED) {
        f->last_integrity = f->integrity;
        DateStamp(&f->last_verified);
        if (f->integrity == MH_INTEGRITY_VERIFIED) {
            /* Proven identical content: the quick check baseline moves to the
             * metadata seen now. */
            f->recorded = state.date;
            f->recorded_size = state.size;
        }
    }
}

/* Records verification results in a new index generation, for locations that
 * still name the same path. */
static void record_verification(const struct MhCatalog *catalog, const struct MhLease *lease)
{
    ObtainSemaphore(&catalog_lock);
    struct LoadedIndex loaded;
    if (load_index(catalog, &loaded) == MH_OK) {
        struct mh_location_rec *updates = AllocVec(sizeof(*updates) * lease->file_count,
                                                   MEMF_ANY | MEMF_CLEAR);
        ULONG count = 0;
        for (ULONG i = 0; updates && i < lease->file_count; ++i) {
            const struct LeaseFile *f = &lease->files[i];
            const int l = mh_index_find_location(&loaded.index, f->sha256);
            if (f->integrity == MH_INTEGRITY_UNVERIFIED || l < 0 || !f->path ||
                mh_alias_compare(loaded.index.locations[l].path, (const char *)f->path))
                continue;
            updates[count] = loaded.index.locations[l];
            updates[count].integrity = (int)f->integrity;
            to_date(&f->last_verified, &updates[count].verified);
            updates[count].date = f->recorded;
            updates[count].size = f->recorded_size;
            ++count;
        }
        if (count) {
            struct mh_change change = {NULL, NULL, NULL, 0, count, updates};
            struct mh_index next;
            if (mh_index_apply(&loaded.index, &change, &allocator, &next) == MH_OK) {
                store_index(catalog, &next, loaded.highest_seen, loaded.index.generation);
                mh_index_free(&next, &allocator);
            }
        }
        FreeVec(updates);
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
}

/* The verdict of a strict resolve: every file available, and unchanged by
 * the quick check, or with verified content when verification was asked. */
static LONG lease_status(const struct MhLease *lease)
{
    for (ULONG i = 0; i < lease->file_count; ++i) {
        const struct LeaseFile *f = &lease->files[i];
        if (f->availability == MH_AVAIL_MISSING || f->availability == MH_AVAIL_OFFLINE)
            return MH_UNAVAILABLE;
        if (lease->flags & MH_RESOLVE_VERIFY) {
            if (f->integrity != MH_INTEGRITY_VERIFIED)
                return MH_INTEGRITY;
        } else if (f->availability != MH_AVAIL_UNCHANGED) {
            return MH_MODIFIED;
        }
    }
    return MH_OK;
}

LONG MhResolve(struct MhCatalog *catalog, CONST_STRPTR name, ULONG flags, struct Hook *progress,
               struct MhLease **result)
{
    if (!result)
        return MH_INVALID;
    *result = NULL;
    if (!catalog || catalog->magic != CATALOG_MAGIC || !name || !is_process() ||
        (flags & ~(MH_RESOLVE_VERIFY | MH_RESOLVE_ANY_STATE)))
        return MH_INVALID;
    const char *text = (const char *)name;
    uint8_t id[MH_DIGEST_BYTES];
    const int by_id = mh_is_digest_text(text);
    if (by_id)
        mh_hex_decode(text, MH_DIGEST_HEX, id);
    else if (!mh_valid_alias(text))
        return MH_INVALID;

    struct MhLease *lease = NULL;
    ObtainSemaphoreShared(&catalog_lock);
    struct LoadedIndex loaded;
    LONG status = load_index(catalog, &loaded);
    if (status == MH_OK) {
        const char *alias = NULL;
        if (!by_id) {
            const int a = mh_index_find_alias(&loaded.index, text);
            if (a < 0)
                status = MH_NOT_FOUND;
            else {
                mh_copy(id, loaded.index.aliases[a].package, MH_DIGEST_BYTES);
                alias = loaded.index.aliases[a].name;
            }
        } else if (mh_index_find_package(&loaded.index, id) < 0) {
            status = MH_NOT_FOUND;
        }
        struct LoadedManifest manifest;
        if (status == MH_OK)
            status = load_manifest(catalog, id, &manifest);
        if (status == MH_OK) {
            status = build_lease(&loaded.index, id, alias, &manifest, &lease);
            free_manifest(&manifest);
        }
    }
    free_loaded(&loaded);
    ReleaseSemaphore(&catalog_lock);
    if (status != MH_OK)
        return status;

    /* Quick check and optional verification, without the catalog lock. */
    APTR quiet = quiet_begin();
    for (ULONG i = 0; i < lease->file_count; ++i) {
        struct LeaseFile *f = &lease->files[i];
        if (f->path)
            f->availability = quick_check((const char *)f->path, f->recorded_size, &f->recorded);
    }
    if (flags & MH_RESOLVE_VERIFY) {
        for (ULONG i = 0; i < lease->file_count; ++i)
            verify_file(&lease->files[i], progress, i, lease->file_count, &status);
        if (status == MH_OK)
            record_verification(catalog, lease);
    }
    quiet_end(quiet);

    lease->flags = flags;
    if (status == MH_OK && !(flags & MH_RESOLVE_ANY_STATE))
        status = lease_status(lease);
    if (status != MH_OK) {
        FreeVec(lease);
        return status;
    }
    count_object(1);
    *result = lease;
    return MH_OK;
}

LONG MhGetPackageInfo(struct MhLease *lease, struct MhPackageInfo *info)
{
    if (!lease || lease->magic != LEASE_MAGIC || !info || info->size < sizeof(*info))
        return MH_INVALID;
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
    return MH_OK;
}

LONG MhGetFileInfo(struct MhLease *lease, ULONG index, struct MhFileInfo *info)
{
    if (!lease || lease->magic != LEASE_MAGIC || !info || info->size < sizeof(*info))
        return MH_INVALID;
    if (index >= lease->file_count)
        return MH_NOT_FOUND;
    const struct LeaseFile *f = &lease->files[index];
    info->name = f->name;
    info->role = f->role;
    info->format = f->format;
    info->format_evidence = f->format_evidence;
    info->bytes = f->bytes;
    mh_copy(info->sha256, f->sha256, MH_DIGEST_BYTES);
    info->path = f->path;
    info->availability = f->availability;
    info->integrity = f->integrity;
    info->last_integrity = f->last_integrity;
    info->last_verified = f->last_verified;
    return MH_OK;
}

LONG MhGetLeaseStatus(struct MhLease *lease)
{
    if (!lease || lease->magic != LEASE_MAGIC)
        return MH_INVALID;
    return lease_status(lease);
}

LONG MhReleaseLease(struct MhLease *lease)
{
    if (!lease || lease->magic != LEASE_MAGIC)
        return MH_INVALID;
    lease->magic = 0;
    FreeVec(lease);
    count_object(-1);
    return MH_OK;
}

CONST_STRPTR MhStatusText(LONG status)
{
    static const char *const texts[] = {
        "ok", "invalid argument", "out of memory", "not found", "alias names another package",
        "malformed catalog data", "unsupported catalog version", "input/output error",
        "canceled", "catalog format limit exceeded", "unavailable", "file modified",
        "integrity mismatch", "busy", "file system cannot report this file's size"};
    if (status < 0 || status >= (LONG)(sizeof(texts) / sizeof(texts[0])))
        return (CONST_STRPTR) "unknown status";
    return (CONST_STRPTR)texts[status];
}
