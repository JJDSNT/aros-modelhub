/* mhcheck: native E1 regression for modelhub.library (ISSUE-0001).
 *
 *   mhcheck ROOT=<empty catalog directory> DATA=<scratch directory>
 *
 * Prints one line per failed check and "mhcheck=pass" at the end when all
 * pass. The catalog files are inspected and damaged directly, through DOS,
 * to exercise recovery. */

#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/execbase.h>
#include <exec/types.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/modelhub.h>
#include <utility/hooks.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/core.h"
#include "../common/sha256_vectors.h"

struct Library *ModelHubBase;

static int failures;
#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            ++failures;                                                   \
            printf("FAIL line %d: %s\n", __LINE__, #condition);           \
        }                                                                 \
    } while (0)

static char root[256], data[256];

static void path_in(char *out, const char *dir, const char *name)
{
    snprintf(out, 512, "%s", dir);
    AddPart((STRPTR)out, (CONST_STRPTR)name, 512);
}

static int put_file(const char *path, const void *bytes, ULONG length)
{
    BPTR file = Open((CONST_STRPTR)path, MODE_NEWFILE);
    if (!file)
        return 0;
    const LONG wrote = length ? Write(file, (APTR)bytes, length) : 0;
    return Close(file) && wrote == (LONG)length;
}

static char *get_file(const char *path, ULONG *length)
{
    BPTR file = Open((CONST_STRPTR)path, MODE_OLDFILE);
    if (!file)
        return NULL;
    Seek(file, 0, OFFSET_END);
    const LONG size = Seek(file, 0, OFFSET_BEGINNING);
    char *buffer = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (buffer && Read(file, buffer, size) != size) {
        free(buffer);
        buffer = NULL;
    }
    Close(file);
    if (buffer) {
        buffer[size] = 0;
        *length = (ULONG)size;
    }
    return buffer;
}

static int data_bytes(const char *name, const void *content, ULONG length, char *path)
{
    path_in(path, data, name);
    return put_file(path, content, length);
}

static int data_file(const char *name, const char *content, char *path)
{
    return data_bytes(name, content, (ULONG)strlen(content), path);
}

static LONG register_files(struct MhCatalog *catalog, const char *alias, ULONG count,
                           const char *const *paths, const char *const *roles,
                           struct Hook *hook, struct MhPackageId *id)
{
    struct MhFileSpec files[4];
    memset(files, 0, sizeof files);
    for (ULONG i = 0; i < count; ++i) {
        files[i].size = sizeof(files[i]);
        files[i].path = (CONST_STRPTR)paths[i];
        files[i].role = (CONST_STRPTR)roles[i];
    }
    struct MhPackageSpec spec = {sizeof(spec), (CONST_STRPTR)alias, (CONST_STRPTR) "text",
                                 NULL, NULL, count, files};
    struct MhPackageId unused;
    return MhRegister(catalog, &spec, hook, id ? id : &unused);
}

static LONG register_one(struct MhCatalog *catalog, const char *alias, const char *path)
{
    const char *roles[] = {"weights"};
    return register_files(catalog, alias, 1, &path, roles, NULL, NULL);
}

/* Highest index generation file in the catalog directory. */
static UQUAD highest_generation(void)
{
    char dir_path[512];
    path_in(dir_path, root, "Catalog");
    BPTR dir = Lock((CONST_STRPTR)dir_path, SHARED_LOCK);
    UQUAD highest = 0;
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    if (dir && fib && Examine(dir, fib))
        while (ExNext(dir, fib))
            if (fib->fib_DirEntryType < 0 && !strncmp((char *)fib->fib_FileName, "Index.", 6)) {
                const UQUAD n = strtoull((char *)fib->fib_FileName + 6, NULL, 10);
                if (n > highest)
                    highest = n;
            }
    if (fib)
        FreeDosObject(DOS_FIB, fib);
    if (dir)
        UnLock(dir);
    return highest;
}

static void index_path(char *out, UQUAD generation)
{
    char name[40], dir[512];
    snprintf(name, sizeof name, "Index.%llu", (unsigned long long)generation);
    path_in(dir, root, "Catalog");
    path_in(out, dir, name);
}

static ULONG entry_count(struct MhCatalog *catalog, LONG *status)
{
    struct MhEnumeration *list;
    *status = MhEnumerate(catalog, &list);
    if (*status != MH_OK)
        return 0;
    struct MhEntry entry = {sizeof(entry)};
    ULONG n = 0;
    while (MhGetEntry(list, n, &entry) == MH_OK)
        ++n;
    MhFreeEnumeration(list);
    return n;
}

static int has_alias(struct MhCatalog *catalog, const char *alias)
{
    struct MhLease *lease;
    if (MhResolve(catalog, (CONST_STRPTR)alias, MH_RESOLVE_ANY_STATE, NULL, &lease) != MH_OK)
        return 0;
    MhReleaseLease(lease);
    return 1;
}

static ULONG file_availability(struct MhLease *lease, ULONG index, ULONG *integrity)
{
    struct MhFileInfo info = {sizeof(info)};
    if (MhGetFileInfo(lease, index, &info) != MH_OK)
        return 99;
    if (integrity)
        *integrity = info.integrity;
    return info.availability;
}

static IPTR cancel_after(struct Hook *hook, APTR object, APTR message)
{
    (void)object;
    (void)message; /* struct MhProgress */
    ULONG *calls = hook->h_Data;
    return ++*calls >= 2;
}

/* ---- checks ------------------------------------------------------------ */

static void check_register_resolve(struct MhCatalog *catalog)
{
    char weights[512], config[512];
    CHECK(data_bytes("model.gguf", "GGUF\3\0\0\0 not a real model", 28, weights));
    CHECK(data_file("model.json", "{\"a\": 1}", config));
    const char *paths[] = {weights, config}, *roles[] = {"weights", "config"};
    struct MhPackageId id, again;
    CHECK(register_files(catalog, "two-files", 2, paths, roles, NULL, &id) == MH_OK);
    /* Same files and metadata: same package id. */
    CHECK(register_files(catalog, "two-files-again", 2, paths, roles, NULL, &again) == MH_OK);
    CHECK(!memcmp(id.digest, again.digest, 32));
    /* Different alias case: the same alias. */
    CHECK(register_files(catalog, "TWO-FILES", 2, paths, roles, NULL, NULL) == MH_OK);

    struct MhLease *lease;
    CHECK(MhResolve(catalog, (CONST_STRPTR) "two-files", 0, NULL, &lease) == MH_OK);
    if (lease) {
        struct MhPackageInfo info = {sizeof(info)};
        CHECK(MhGetPackageInfo(lease, &info) == MH_OK && info.file_count == 2 &&
              !memcmp(info.id.digest, id.digest, 32) &&
              !strcmp((char *)info.source, "local-reference") &&
              info.modality_evidence == MH_EVIDENCE_DECLARED &&
              info.license_evidence == MH_EVIDENCE_UNKNOWN);
        struct MhFileInfo f = {sizeof(f)};
        CHECK(MhGetFileInfo(lease, 0, &f) == MH_OK && !strcmp((char *)f.format, "gguf") &&
              f.format_evidence == MH_EVIDENCE_INFERRED && f.availability == MH_AVAIL_UNCHANGED &&
              f.integrity == MH_INTEGRITY_UNVERIFIED && f.last_integrity == MH_INTEGRITY_VERIFIED);
        uint8_t digest[32];
        mh_sha256("GGUF\3\0\0\0 not a real model", 28, digest);
        CHECK(!memcmp(f.sha256, digest, 32));
        CHECK(MhGetFileInfo(lease, 1, &f) == MH_OK && !strcmp((char *)f.format, "unknown") &&
              f.format_evidence == MH_EVIDENCE_UNKNOWN && !strcmp((char *)f.role, "config"));
        CHECK(MhGetFileInfo(lease, 2, &f) == MH_NOT_FOUND);
        MhReleaseLease(lease);
    }
    /* By package id. */
    char text[65];
    mh_hex_encode(id.digest, text);
    CHECK(MhResolve(catalog, (CONST_STRPTR)text, 0, NULL, &lease) == MH_OK);
    if (lease)
        MhReleaseLease(lease);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "no-such-alias", 0, NULL, &lease) == MH_NOT_FOUND);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "bad alias", 0, NULL, &lease) == MH_INVALID);

    /* Invalid registrations change nothing. */
    const char *dup_paths[] = {weights, weights}, *dup_roles[] = {"weights", "other"};
    CHECK(register_files(catalog, "dup", 2, dup_paths, dup_roles, NULL, NULL) == MH_INVALID);
    const char *dir_paths[] = {data};
    CHECK(register_files(catalog, "dir", 1, dir_paths, roles, NULL, NULL) == MH_UNAVAILABLE);
    char other[512];
    CHECK(data_file("other.bin", "other content", other));
    CHECK(register_one(catalog, "two-files", other) == MH_EXISTS);
}

/* D2: the quick check sees availability and metadata change only;
 * verification sees content. */
static void check_quick_check_and_integrity(struct MhCatalog *catalog)
{
    char path[512];
    CHECK(data_file("weights.bin", "0123456789abcdef", path));
    CHECK(register_one(catalog, "integrity", path) == MH_OK);
    struct MhLease *lease;
    ULONG integrity;

    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_VERIFY, NULL, &lease) == MH_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == MH_AVAIL_UNCHANGED &&
              integrity == MH_INTEGRITY_VERIFIED);
        MhReleaseLease(lease);
    }

    /* Same size, same date, other content: the quick check cannot see it. */
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
    struct DateStamp date = {0};
    if (lock && fib && Examine(lock, fib))
        date = fib->fib_Date;
    if (lock)
        UnLock(lock);
    FreeDosObject(DOS_FIB, fib);
    CHECK(put_file(path, "0123456789abcdeX", 16));
    CHECK(SetFileDate((CONST_STRPTR)path, &date));
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == MH_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == MH_AVAIL_UNCHANGED &&
              integrity == MH_INTEGRITY_UNVERIFIED);
        MhReleaseLease(lease);
    }
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_VERIFY, NULL, &lease) ==
          MH_INTEGRITY);
    /* The same verdict, with the states of this verification, from a lease. */
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_VERIFY | MH_RESOLVE_ANY_STATE,
                    NULL, &lease) == MH_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == MH_AVAIL_UNCHANGED &&
              integrity == MH_INTEGRITY_MISMATCH && MhGetLeaseStatus(lease) == MH_INTEGRITY);
        MhReleaseLease(lease);
    }
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_ANY_STATE, NULL, &lease) == MH_OK);
    if (lease) { /* the mismatch is recorded */
        struct MhFileInfo f = {sizeof(f)};
        CHECK(MhGetFileInfo(lease, 0, &f) == MH_OK && f.last_integrity == MH_INTEGRITY_MISMATCH &&
              f.last_verified.ds_Days != 0);
        MhReleaseLease(lease);
    }

    /* Restored content verifies again, even with a new date. Wait past the
     * file system's timestamp resolution so the new date differs. */
    Delay(150);
    CHECK(put_file(path, "0123456789abcdef", 16));
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == MH_MODIFIED);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_VERIFY, NULL, &lease) == MH_OK);
    if (lease)
        MhReleaseLease(lease);
    /* Verification moved the quick-check baseline to the new date. */
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == MH_OK);
    if (lease)
        MhReleaseLease(lease);

    /* Size change: modified. Deleted: missing. */
    CHECK(put_file(path, "0123456789abcdef+", 17));
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == MH_MODIFIED);
    CHECK(DeleteFile((CONST_STRPTR)path));
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == MH_UNAVAILABLE);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "integrity", MH_RESOLVE_ANY_STATE, NULL, &lease) == MH_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, NULL) == MH_AVAIL_MISSING);
        MhReleaseLease(lease);
    }
}

static void *test_alloc(size_t bytes, void *context)
{
    (void)context;
    return calloc(1, bytes);
}

static void test_free(void *memory, void *context)
{
    (void)context;
    free(memory);
}

/* A location on a volume that is not mounted reports offline, without a
 * requester. The record is written as a newer index generation. */
static void check_offline(struct MhCatalog *catalog)
{
    char path[512], current[512], next[512];
    CHECK(data_file("offline.bin", "offline content", path));
    CHECK(register_one(catalog, "offline", path) == MH_OK);
    const UQUAD generation = highest_generation();
    index_path(current, generation);
    ULONG length;
    char *text = get_file(current, &length);
    CHECK(text != NULL);
    if (!text)
        return;
    const struct mh_alloc allocator = {test_alloc, test_free, NULL};
    struct mh_index index, changed;
    CHECK(mh_index_parse(text, length, &allocator, &index) == MH_OK);
    uint8_t artifact[32];
    mh_sha256("offline content", 15, artifact);
    const int at = mh_index_find_location(&index, artifact);
    CHECK(at >= 0);
    if (at >= 0) {
        struct mh_location_rec moved = index.locations[at];
        moved.path = "NoSuchVolume:offline.bin";
        struct mh_change change = {NULL, NULL, NULL, 0, 1, &moved};
        CHECK(mh_index_apply(&index, &change, &allocator, &changed) == MH_OK);
        const size_t n = mh_index_write(&changed, NULL, 0);
        char *out = malloc(n);
        mh_index_write(&changed, out, n);
        index_path(next, changed.generation);
        CHECK(put_file(next, out, (ULONG)n));
        free(out);
        mh_index_free(&changed, &allocator);
        struct MhLease *lease;
        CHECK(MhResolve(catalog, (CONST_STRPTR) "offline", 0, NULL, &lease) == MH_UNAVAILABLE);
        CHECK(MhResolve(catalog, (CONST_STRPTR) "offline", MH_RESOLVE_ANY_STATE, NULL, &lease) == MH_OK);
        if (lease) {
            CHECK(file_availability(lease, 0, NULL) == MH_AVAIL_OFFLINE);
            MhReleaseLease(lease);
        }
    }
    mh_index_free(&index, &allocator);
    free(text);
}

static void check_recovery(struct MhCatalog *catalog)
{
    char a[512], b[512], damaged[512];
    LONG status;
    CHECK(data_file("recover-a.bin", "recover a", a));
    CHECK(data_file("recover-b.bin", "recover b", b));
    CHECK(register_one(catalog, "recover-a", a) == MH_OK);
    const ULONG before = entry_count(catalog, &status);
    CHECK(register_one(catalog, "recover-b", b) == MH_OK);
    CHECK(entry_count(catalog, &status) == before + 1);

    /* Corrupted newest generation: the previous one is used. */
    const UQUAD newest = highest_generation();
    index_path(damaged, newest);
    ULONG length;
    char *text = get_file(damaged, &length);
    CHECK(text && length > 40);
    if (text) {
        text[length / 2] ^= 1;
        CHECK(put_file(damaged, text, length));
        free(text);
    }
    CHECK(entry_count(catalog, &status) == before && status == MH_OK);
    CHECK(has_alias(catalog, "recover-a") && !has_alias(catalog, "recover-b"));
    /* The next write supersedes the damaged generation. */
    CHECK(register_one(catalog, "recover-b", b) == MH_OK);
    CHECK(highest_generation() == newest + 1);
    CHECK(has_alias(catalog, "recover-a") && has_alias(catalog, "recover-b"));
    BPTR gone = Lock((CONST_STRPTR)damaged, SHARED_LOCK);
    CHECK(!gone);
    if (gone)
        UnLock(gone);

    /* Truncated generation: same fallback. */
    index_path(damaged, highest_generation());
    text = get_file(damaged, &length);
    if (text) {
        CHECK(put_file(damaged, text, length - 5));
        free(text);
    }
    CHECK(entry_count(catalog, &status) == before && status == MH_OK);
    CHECK(register_one(catalog, "recover-b", b) == MH_OK);

    /* A newer format version is not overwritten or bypassed. */
    char future[512];
    const char body[] = "modelhub-index 2\ngeneration 999\n";
    uint8_t digest[32];
    char hex[65], content[256];
    mh_sha256(body, strlen(body), digest);
    mh_hex_encode(digest, hex);
    snprintf(content, sizeof content, "%schecksum %s\n", body, hex);
    index_path(future, 999);
    CHECK(put_file(future, content, (ULONG)strlen(content)));
    entry_count(catalog, &status);
    CHECK(status == MH_UNSUPPORTED);
    CHECK(register_one(catalog, "recover-c", a) == MH_UNSUPPORTED);
    CHECK(DeleteFile((CONST_STRPTR)future));
    CHECK(entry_count(catalog, &status) >= before + 1 && status == MH_OK);

    /* Failed write: the previous generation stays in force. */
    const UQUAD current = highest_generation();
    char blocker[512];
    index_path(blocker, current + 1);
    BPTR dir = CreateDir((CONST_STRPTR)blocker);
    CHECK(dir != BNULL);
    if (dir)
        UnLock(dir);
    const ULONG count = entry_count(catalog, &status);
    CHECK(register_one(catalog, "blocked", a) == MH_IO);
    CHECK(entry_count(catalog, &status) == count && status == MH_OK && !has_alias(catalog, "blocked"));
    CHECK(highest_generation() == current);
    CHECK(DeleteFile((CONST_STRPTR)blocker));
    CHECK(register_one(catalog, "blocked", a) == MH_OK);
}

static void check_manifest_damage(struct MhCatalog *catalog)
{
    char a[512], b[512];
    struct MhPackageId ida, idb;
    const char *roles[] = {"weights"};
    CHECK(data_file("manifest-a.bin", "manifest a", a));
    CHECK(data_file("manifest-b.bin", "manifest b", b));
    const char *pa[] = {a}, *pb[] = {b};
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, &ida) == MH_OK);
    CHECK(register_files(catalog, "manifest-b", 1, pb, roles, NULL, &idb) == MH_OK);
    char hexa[65], hexb[65], name[80], dir[512], ma[512], mb[512];
    mh_hex_encode(ida.digest, hexa);
    mh_hex_encode(idb.digest, hexb);
    path_in(dir, root, "Catalog/Packages");
    snprintf(name, sizeof name, "%s.manifest", hexa);
    path_in(ma, dir, name);
    snprintf(name, sizeof name, "%s.manifest", hexb);
    path_in(mb, dir, name);
    ULONG la, lb;
    char *ta = get_file(ma, &la), *tb = get_file(mb, &lb);
    CHECK(ta && tb);
    if (!ta || !tb)
        return;
    struct MhLease *lease;
    CHECK(put_file(ma, ta, la - 3)); /* truncated */
    CHECK(MhResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == MH_MALFORMED);
    CHECK(put_file(ma, tb, lb)); /* another package's manifest under this name */
    CHECK(MhResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == MH_MALFORMED);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "manifest-b", 0, NULL, &lease) == MH_OK);
    if (lease)
        MhReleaseLease(lease);
    /* Registering again republishes a valid manifest. */
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, NULL) == MH_OK);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == MH_OK);
    if (lease)
        MhReleaseLease(lease);
    free(ta);
    free(tb);

    /* A stale temporary from an interrupted publication is removed. */
    char stale[512];
    snprintf(name, sizeof name, "%s.tmp", hexa);
    path_in(stale, dir, name);
    CHECK(put_file(stale, "partial", 7));
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, NULL) == MH_OK);
    BPTR left = Lock((CONST_STRPTR)stale, SHARED_LOCK);
    CHECK(!left);
    if (left)
        UnLock(left);
}

static void check_cancel_and_leases(struct MhCatalog *catalog)
{
    /* Cancel during hashing: nothing changes. */
    char big[512];
    path_in(big, data, "big.bin");
    char *block = malloc(200000);
    memset(block, 'm', 200000);
    CHECK(put_file(big, block, 200000));
    free(block);
    LONG status;
    const ULONG before = entry_count(catalog, &status);
    const UQUAD generation = highest_generation();
    ULONG calls = 0;
    struct Hook hook = {{NULL, NULL}, (HOOKFUNC)cancel_after, NULL, &calls};
    const char *paths[] = {big}, *roles[] = {"weights"};
    CHECK(register_files(catalog, "canceled", 1, paths, roles, &hook, NULL) == MH_CANCELED);
    CHECK(calls == 2 && entry_count(catalog, &status) == before);
    CHECK(highest_generation() == generation && !has_alias(catalog, "canceled"));

    /* A lease is a snapshot: alias changes do not affect it. */
    char x[512], y[512];
    struct MhPackageId idx, idy;
    CHECK(data_file("lease-x.bin", "lease x", x));
    CHECK(data_file("lease-y.bin", "lease y", y));
    const char *px[] = {x}, *py[] = {y};
    CHECK(register_files(catalog, "leased", 1, px, roles, NULL, &idx) == MH_OK);
    CHECK(register_files(catalog, "lease-other", 1, py, roles, NULL, &idy) == MH_OK);
    struct MhLease *lease;
    CHECK(MhResolve(catalog, (CONST_STRPTR) "leased", 0, NULL, &lease) == MH_OK);
    CHECK(MhSetAlias(catalog, (CONST_STRPTR) "leased", &idy, 0) == MH_EXISTS);
    CHECK(MhSetAlias(catalog, (CONST_STRPTR) "leased", &idy, MH_ALIAS_REPLACE) == MH_OK);
    if (lease) {
        struct MhPackageInfo info = {sizeof(info)};
        struct MhFileInfo f = {sizeof(f)};
        CHECK(MhGetPackageInfo(lease, &info) == MH_OK && !memcmp(info.id.digest, idx.digest, 32));
        CHECK(MhGetFileInfo(lease, 0, &f) == MH_OK && strstr((char *)f.path, "lease-x.bin"));
        MhReleaseLease(lease);
    }
    struct MhLease *now;
    CHECK(MhResolve(catalog, (CONST_STRPTR) "leased", 0, NULL, &now) == MH_OK);
    if (now) {
        struct MhPackageInfo info = {sizeof(info)};
        CHECK(MhGetPackageInfo(now, &info) == MH_OK && !memcmp(info.id.digest, idy.digest, 32));
        MhReleaseLease(now);
    }
    /* The previous package remains, by id, in the enumeration. */
    struct MhEnumeration *list;
    CHECK(MhEnumerate(catalog, &list) == MH_OK);
    if (list) {
        struct MhEntry e = {sizeof(e)};
        int unnamed = 0;
        for (ULONG i = 0; MhGetEntry(list, i, &e) == MH_OK; ++i)
            unnamed |= !e.alias && !memcmp(e.id.digest, idx.digest, 32);
        CHECK(unnamed);
        MhFreeEnumeration(list);
    }
    CHECK(MhReleaseLease(NULL) == MH_INVALID);
}

/* Two processes register concurrently. */
struct Worker {
    int id, failures;
    volatile int done;
    struct Task *parent;
};

static void worker_entry(void)
{
    struct Worker *w = (struct Worker *)FindTask(NULL)->tc_UserData;
    struct TagItem tags[] = {{MHA_Root, (IPTR)root}, {TAG_DONE, 0}};
    struct MhCatalog *catalog;
    if (MhOpenCatalog(tags, &catalog) != MH_OK) {
        w->failures = 100;
    } else {
        for (int i = 0; i < 8; ++i) {
            char name[64], path[512], content[64];
            snprintf(name, sizeof name, "w%d-%d", w->id, i);
            snprintf(content, sizeof content, "worker %d file %d", w->id, i);
            path_in(path, data, name);
            if (!put_file(path, content, (ULONG)strlen(content)) ||
                register_one(catalog, name, path) != MH_OK)
                ++w->failures;
        }
        MhCloseCatalog(catalog);
    }
    Forbid();
    w->done = 1;
    Signal(w->parent, SIGBREAKF_CTRL_F);
}

static void check_concurrency(struct MhCatalog *catalog)
{
    struct Worker workers[2] = {{1, 0, 0, FindTask(NULL)}, {2, 0, 0, FindTask(NULL)}};
    for (int k = 0; k < 2; ++k) {
        struct Process *p = CreateNewProcTags(NP_Entry, (IPTR)worker_entry, NP_Name, (IPTR) "mhworker",
                                              NP_UserData, (IPTR)&workers[k], NP_StackSize, 65536,
                                              NP_Output, (IPTR)Output(), NP_CloseOutput, FALSE,
                                              TAG_DONE);
        CHECK(p != NULL);
        if (!p)
            workers[k].done = 1;
    }
    while (!workers[0].done || !workers[1].done)
        Wait(SIGBREAKF_CTRL_F);
    CHECK(workers[0].failures == 0 && workers[1].failures == 0);
    for (int k = 1; k <= 2; ++k)
        for (int i = 0; i < 8; ++i) {
            char name[64];
            snprintf(name, sizeof name, "w%d-%d", k, i);
            CHECK(has_alias(catalog, name));
        }
}

/* The library refuses expunge while a lease is alive. */
static void check_expunge(void)
{
    struct TagItem tags[] = {{MHA_Root, (IPTR)root}, {TAG_DONE, 0}};
    struct MhCatalog *catalog;
    struct MhLease *lease = NULL;
    CHECK(MhOpenCatalog(tags, &catalog) == MH_OK);
    CHECK(MhResolve(catalog, (CONST_STRPTR) "manifest-b", 0, NULL, &lease) == MH_OK);
    MhCloseCatalog(catalog);
    struct Library *base = ModelHubBase;
    CloseLibrary(base);
    Forbid();
    struct Library *found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)MODELHUB_NAME);
    if (found)
        RemLibrary(found);
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)MODELHUB_NAME);
    Permit();
    CHECK(found == base);
    ModelHubBase = OpenLibrary((CONST_STRPTR)MODELHUB_NAME, 0);
    CHECK(ModelHubBase == base);
    if (lease)
        CHECK(MhReleaseLease(lease) == MH_OK);
    CloseLibrary(ModelHubBase);
    Forbid();
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)MODELHUB_NAME);
    if (found)
        RemLibrary(found);
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)MODELHUB_NAME);
    Permit();
    CHECK(found == NULL);
    ModelHubBase = NULL;
}

int main(void)
{
    IPTR args[2] = {0};
    struct RDArgs *rd = ReadArgs((CONST_STRPTR) "ROOT/A,DATA/A", args, NULL);
    if (!rd) {
        PrintFault(IoErr(), (CONST_STRPTR) "mhcheck");
        return RETURN_FAIL;
    }
    setvbuf(stdout, NULL, _IONBF, 0); /* keep output up to a crash */
    snprintf(root, sizeof root, "%s", (char *)args[0]);
    snprintf(data, sizeof data, "%s", (char *)args[1]);
    FreeArgs(rd);

    CHECK(mh_check_sha256_vectors() == 0); /* mbedcrypto from the pair's SDK */
    ModelHubBase = OpenLibrary((CONST_STRPTR)MODELHUB_NAME, 0);
    CHECK(ModelHubBase != NULL);
    if (!ModelHubBase)
        return RETURN_FAIL;
    struct MhCatalog *catalog;
    struct TagItem missing[] = {{MHA_Root, (IPTR) "NoSuchVolume:"}, {TAG_DONE, 0}};
    CHECK(MhOpenCatalog(missing, &catalog) == MH_UNAVAILABLE);
    struct TagItem tags[] = {{MHA_Root, (IPTR)root}, {TAG_DONE, 0}};
    CHECK(MhOpenCatalog(tags, &catalog) == MH_OK);
    if (catalog) {
        LONG status;
        CHECK(entry_count(catalog, &status) == 0 && status == MH_OK); /* empty catalog */
        check_register_resolve(catalog);
        printf("step register-resolve failures=%d\n", failures);
        check_quick_check_and_integrity(catalog);
        printf("step quick-check-integrity failures=%d\n", failures);
        check_offline(catalog);
        printf("step offline failures=%d\n", failures);
        check_recovery(catalog);
        printf("step recovery failures=%d\n", failures);
        check_manifest_damage(catalog);
        printf("step manifest-damage failures=%d\n", failures);
        check_cancel_and_leases(catalog);
        printf("step cancel-leases failures=%d\n", failures);
        check_concurrency(catalog);
        printf("step concurrency failures=%d\n", failures);
        MhCloseCatalog(catalog);
    }
    check_expunge();
    printf("step expunge failures=%d\n", failures);
    if (failures) {
        printf("mhcheck=fail (%d)\n", failures);
        return RETURN_FAIL;
    }
    printf("mhcheck=pass\n");
    return RETURN_OK;
}
