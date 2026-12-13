/* pascheck: native E1 regression for passarela.library (ISSUE-0001).
 *
 *   pascheck ROOT=<empty catalog directory> DATA=<scratch directory>
 *
 * Prints one line per failed check and "pascheck=pass" at the end when all
 * pass. The catalog files are inspected and damaged directly, through DOS,
 * to exercise recovery. */

#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/execbase.h>
#include <exec/types.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/passarela.h>
#include <utility/hooks.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/core.h"
#include "../common/sha256_vectors.h"

struct Library *PassarelaBase;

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

static LONG register_files(struct PasCatalog *catalog, const char *alias, ULONG count,
                           const char *const *paths, const char *const *roles,
                           struct Hook *hook, struct PasPackageId *id)
{
    struct PasFileSpec files[4];
    memset(files, 0, sizeof files);
    for (ULONG i = 0; i < count; ++i) {
        files[i].size = sizeof(files[i]);
        files[i].path = (CONST_STRPTR)paths[i];
        files[i].role = (CONST_STRPTR)roles[i];
    }
    struct PasPackageSpec spec = {sizeof(spec), (CONST_STRPTR)alias, (CONST_STRPTR) "text",
                                 NULL, NULL, count, files};
    struct PasPackageId unused;
    return PasRegister(catalog, &spec, hook, id ? id : &unused);
}

static LONG register_one(struct PasCatalog *catalog, const char *alias, const char *path)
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

static ULONG entry_count(struct PasCatalog *catalog, LONG *status)
{
    struct PasEnumeration *list;
    *status = PasEnumerate(catalog, &list);
    if (*status != PAS_OK)
        return 0;
    struct PasEntry entry = {sizeof(entry)};
    ULONG n = 0;
    while (PasGetEntry(list, n, &entry) == PAS_OK)
        ++n;
    PasFreeEnumeration(list);
    return n;
}

static int has_alias(struct PasCatalog *catalog, const char *alias)
{
    struct PasLease *lease;
    if (PasResolve(catalog, (CONST_STRPTR)alias, PAS_RESOLVE_ANY_STATE, NULL, &lease) != PAS_OK)
        return 0;
    PasReleaseLease(lease);
    return 1;
}

static ULONG file_availability(struct PasLease *lease, ULONG index, ULONG *integrity)
{
    struct PasFileInfo info = {sizeof(info)};
    if (PasGetFileInfo(lease, index, &info) != PAS_OK)
        return 99;
    if (integrity)
        *integrity = info.integrity;
    return info.availability;
}

static IPTR cancel_after(struct Hook *hook, APTR object, APTR message)
{
    (void)object;
    (void)message; /* struct PasProgress */
    ULONG *calls = hook->h_Data;
    return ++*calls >= 2;
}

/* ---- checks ------------------------------------------------------------ */

static void check_register_resolve(struct PasCatalog *catalog)
{
    char weights[512], config[512];
    CHECK(data_bytes("model.gguf", "GGUF\3\0\0\0 not a real model", 28, weights));
    CHECK(data_file("model.json", "{\"a\": 1}", config));
    const char *paths[] = {weights, config}, *roles[] = {"weights", "config"};
    struct PasPackageId id, again;
    CHECK(register_files(catalog, "two-files", 2, paths, roles, NULL, &id) == PAS_OK);
    /* Same files and metadata: same package id. */
    CHECK(register_files(catalog, "two-files-again", 2, paths, roles, NULL, &again) == PAS_OK);
    CHECK(!memcmp(id.digest, again.digest, 32));
    /* Different alias case: the same alias. */
    CHECK(register_files(catalog, "TWO-FILES", 2, paths, roles, NULL, NULL) == PAS_OK);

    struct PasLease *lease;
    CHECK(PasResolve(catalog, (CONST_STRPTR) "two-files", 0, NULL, &lease) == PAS_OK);
    if (lease) {
        struct PasPackageInfo info = {sizeof(info)};
        CHECK(PasGetPackageInfo(lease, &info) == PAS_OK && info.file_count == 2 &&
              !memcmp(info.id.digest, id.digest, 32) &&
              !strcmp((char *)info.source, "local-reference") &&
              info.modality_evidence == PAS_EVIDENCE_DECLARED &&
              info.license_evidence == PAS_EVIDENCE_UNKNOWN);
        struct PasFileInfo f = {sizeof(f)};
        CHECK(PasGetFileInfo(lease, 0, &f) == PAS_OK && !strcmp((char *)f.format, "gguf") &&
              f.format_evidence == PAS_EVIDENCE_INFERRED && f.availability == PAS_AVAIL_UNCHANGED &&
              f.integrity == PAS_INTEGRITY_UNVERIFIED && f.last_integrity == PAS_INTEGRITY_VERIFIED);
        uint8_t digest[32];
        pas_sha256("GGUF\3\0\0\0 not a real model", 28, digest);
        CHECK(!memcmp(f.sha256, digest, 32));
        CHECK(PasGetFileInfo(lease, 1, &f) == PAS_OK && !strcmp((char *)f.format, "unknown") &&
              f.format_evidence == PAS_EVIDENCE_UNKNOWN && !strcmp((char *)f.role, "config"));
        CHECK(PasGetFileInfo(lease, 2, &f) == PAS_NOT_FOUND);
        PasReleaseLease(lease);
    }
    /* By package id. */
    char text[65];
    pas_hex_encode(id.digest, text);
    CHECK(PasResolve(catalog, (CONST_STRPTR)text, 0, NULL, &lease) == PAS_OK);
    if (lease)
        PasReleaseLease(lease);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "no-such-alias", 0, NULL, &lease) == PAS_NOT_FOUND);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "bad alias", 0, NULL, &lease) == PAS_INVALID);

    /* Invalid registrations change nothing. */
    const char *dup_paths[] = {weights, weights}, *dup_roles[] = {"weights", "other"};
    CHECK(register_files(catalog, "dup", 2, dup_paths, dup_roles, NULL, NULL) == PAS_INVALID);
    const char *dir_paths[] = {data};
    CHECK(register_files(catalog, "dir", 1, dir_paths, roles, NULL, NULL) == PAS_UNAVAILABLE);
    char other[512];
    CHECK(data_file("other.bin", "other content", other));
    CHECK(register_one(catalog, "two-files", other) == PAS_EXISTS);
}

/* E2 without an engine: inference.library is absent from this guest, so an
 * assessment is "unavailable" and nothing else changes. */
static void check_assess_without_engine(struct PasCatalog *catalog)
{
    struct PasLease *lease = NULL;
    CHECK(PasResolve(catalog, (CONST_STRPTR) "two-files", 0, NULL, &lease) == PAS_OK);
    if (!lease)
        return;
    struct PasAssessment a = {sizeof(a)};
    CHECK(PasAssess(lease, 0, NULL, &a) == PAS_OK && a.size == sizeof(a) &&
          a.result == PAS_ASSESS_UNAVAILABLE && a.reason && !a.engine && !a.backend && !a.flags &&
          (a.time.ds_Days || a.time.ds_Minute || a.time.ds_Tick));
    CHECK(PasAssess(lease, 1, NULL, &a) == PAS_OK && a.result == PAS_ASSESS_UNAVAILABLE);
    CHECK(PasAssess(lease, 2, NULL, &a) == PAS_NOT_FOUND);
    CHECK(PasAssess(NULL, 0, NULL, &a) == PAS_INVALID);
    CHECK(PasAssess(lease, 0, NULL, NULL) == PAS_INVALID);
    struct PasAssessment small = {sizeof(small) - 4};
    CHECK(PasAssess(lease, 0, NULL, &small) == PAS_INVALID);
    struct TagItem tags[] = {{TAG_USER, 0}, {TAG_DONE, 0}};
    CHECK(PasAssess(lease, 0, tags, &a) == PAS_INVALID);
    CHECK(PasGetLeaseStatus(lease) == PAS_OK);
    CHECK(PasReleaseLease(lease) == PAS_OK);
    CHECK(!strcmp((const char *)PasStatusText(PAS_ENGINE), "execution engine refused the model"));
}

/* D2: the quick check sees availability and metadata change only;
 * verification sees content. */
static void check_quick_check_and_integrity(struct PasCatalog *catalog)
{
    char path[512];
    CHECK(data_file("weights.bin", "0123456789abcdef", path));
    CHECK(register_one(catalog, "integrity", path) == PAS_OK);
    struct PasLease *lease;
    ULONG integrity;

    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_VERIFY, NULL, &lease) == PAS_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == PAS_AVAIL_UNCHANGED &&
              integrity == PAS_INTEGRITY_VERIFIED);
        PasReleaseLease(lease);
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
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == PAS_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == PAS_AVAIL_UNCHANGED &&
              integrity == PAS_INTEGRITY_UNVERIFIED);
        PasReleaseLease(lease);
    }
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_VERIFY, NULL, &lease) ==
          PAS_INTEGRITY);
    /* The same verdict, with the states of this verification, from a lease. */
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_VERIFY | PAS_RESOLVE_ANY_STATE,
                    NULL, &lease) == PAS_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, &integrity) == PAS_AVAIL_UNCHANGED &&
              integrity == PAS_INTEGRITY_MISMATCH && PasGetLeaseStatus(lease) == PAS_INTEGRITY);
        PasReleaseLease(lease);
    }
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_ANY_STATE, NULL, &lease) == PAS_OK);
    if (lease) { /* the mismatch is recorded */
        struct PasFileInfo f = {sizeof(f)};
        CHECK(PasGetFileInfo(lease, 0, &f) == PAS_OK && f.last_integrity == PAS_INTEGRITY_MISMATCH &&
              f.last_verified.ds_Days != 0);
        PasReleaseLease(lease);
    }

    /* Restored content verifies again, even with a new date. Wait past the
     * file system's timestamp resolution so the new date differs. */
    Delay(150);
    CHECK(put_file(path, "0123456789abcdef", 16));
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == PAS_MODIFIED);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_VERIFY, NULL, &lease) == PAS_OK);
    if (lease)
        PasReleaseLease(lease);
    /* Verification moved the quick-check baseline to the new date. */
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == PAS_OK);
    if (lease)
        PasReleaseLease(lease);

    /* Size change: modified. Deleted: missing. */
    CHECK(put_file(path, "0123456789abcdef+", 17));
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == PAS_MODIFIED);
    CHECK(DeleteFile((CONST_STRPTR)path));
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", 0, NULL, &lease) == PAS_UNAVAILABLE);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "integrity", PAS_RESOLVE_ANY_STATE, NULL, &lease) == PAS_OK);
    if (lease) {
        CHECK(file_availability(lease, 0, NULL) == PAS_AVAIL_MISSING);
        PasReleaseLease(lease);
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
static void check_offline(struct PasCatalog *catalog)
{
    char path[512], current[512], next[512];
    CHECK(data_file("offline.bin", "offline content", path));
    CHECK(register_one(catalog, "offline", path) == PAS_OK);
    const UQUAD generation = highest_generation();
    index_path(current, generation);
    ULONG length;
    char *text = get_file(current, &length);
    CHECK(text != NULL);
    if (!text)
        return;
    const struct pas_alloc allocator = {test_alloc, test_free, NULL};
    struct pas_index index, changed;
    CHECK(pas_index_parse(text, length, &allocator, &index) == PAS_OK);
    uint8_t artifact[32];
    pas_sha256("offline content", 15, artifact);
    const int at = pas_index_find_location(&index, artifact);
    CHECK(at >= 0);
    if (at >= 0) {
        struct pas_location_rec moved = index.locations[at];
        moved.path = "NoSuchVolume:offline.bin";
        struct pas_change change = {NULL, NULL, NULL, 0, 1, &moved};
        CHECK(pas_index_apply(&index, &change, &allocator, &changed) == PAS_OK);
        const size_t n = pas_index_write(&changed, NULL, 0);
        char *out = malloc(n);
        pas_index_write(&changed, out, n);
        index_path(next, changed.generation);
        CHECK(put_file(next, out, (ULONG)n));
        free(out);
        pas_index_free(&changed, &allocator);
        struct PasLease *lease;
        CHECK(PasResolve(catalog, (CONST_STRPTR) "offline", 0, NULL, &lease) == PAS_UNAVAILABLE);
        CHECK(PasResolve(catalog, (CONST_STRPTR) "offline", PAS_RESOLVE_ANY_STATE, NULL, &lease) == PAS_OK);
        if (lease) {
            CHECK(file_availability(lease, 0, NULL) == PAS_AVAIL_OFFLINE);
            PasReleaseLease(lease);
        }
    }
    pas_index_free(&index, &allocator);
    free(text);
}

static void check_recovery(struct PasCatalog *catalog)
{
    char a[512], b[512], damaged[512];
    LONG status;
    CHECK(data_file("recover-a.bin", "recover a", a));
    CHECK(data_file("recover-b.bin", "recover b", b));
    CHECK(register_one(catalog, "recover-a", a) == PAS_OK);
    const ULONG before = entry_count(catalog, &status);
    CHECK(register_one(catalog, "recover-b", b) == PAS_OK);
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
    CHECK(entry_count(catalog, &status) == before && status == PAS_OK);
    CHECK(has_alias(catalog, "recover-a") && !has_alias(catalog, "recover-b"));
    /* The next write supersedes the damaged generation. */
    CHECK(register_one(catalog, "recover-b", b) == PAS_OK);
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
    CHECK(entry_count(catalog, &status) == before && status == PAS_OK);
    CHECK(register_one(catalog, "recover-b", b) == PAS_OK);

    /* A newer format version is not overwritten or bypassed. */
    char future[512];
    const char body[] = "passarela-index 2\ngeneration 999\n";
    uint8_t digest[32];
    char hex[65], content[256];
    pas_sha256(body, strlen(body), digest);
    pas_hex_encode(digest, hex);
    snprintf(content, sizeof content, "%schecksum %s\n", body, hex);
    index_path(future, 999);
    CHECK(put_file(future, content, (ULONG)strlen(content)));
    entry_count(catalog, &status);
    CHECK(status == PAS_UNSUPPORTED);
    CHECK(register_one(catalog, "recover-c", a) == PAS_UNSUPPORTED);
    CHECK(DeleteFile((CONST_STRPTR)future));
    CHECK(entry_count(catalog, &status) >= before + 1 && status == PAS_OK);

    /* Failed write: the previous generation stays in force. */
    const UQUAD current = highest_generation();
    char blocker[512];
    index_path(blocker, current + 1);
    BPTR dir = CreateDir((CONST_STRPTR)blocker);
    CHECK(dir != BNULL);
    if (dir)
        UnLock(dir);
    const ULONG count = entry_count(catalog, &status);
    CHECK(register_one(catalog, "blocked", a) == PAS_IO);
    CHECK(entry_count(catalog, &status) == count && status == PAS_OK && !has_alias(catalog, "blocked"));
    CHECK(highest_generation() == current);
    CHECK(DeleteFile((CONST_STRPTR)blocker));
    CHECK(register_one(catalog, "blocked", a) == PAS_OK);
}

static void check_manifest_damage(struct PasCatalog *catalog)
{
    char a[512], b[512];
    struct PasPackageId ida, idb;
    const char *roles[] = {"weights"};
    CHECK(data_file("manifest-a.bin", "manifest a", a));
    CHECK(data_file("manifest-b.bin", "manifest b", b));
    const char *pa[] = {a}, *pb[] = {b};
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, &ida) == PAS_OK);
    CHECK(register_files(catalog, "manifest-b", 1, pb, roles, NULL, &idb) == PAS_OK);
    char hexa[65], hexb[65], name[80], dir[512], ma[512], mb[512];
    pas_hex_encode(ida.digest, hexa);
    pas_hex_encode(idb.digest, hexb);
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
    struct PasLease *lease;
    CHECK(put_file(ma, ta, la - 3)); /* truncated */
    CHECK(PasResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == PAS_MALFORMED);
    CHECK(put_file(ma, tb, lb)); /* another package's manifest under this name */
    CHECK(PasResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == PAS_MALFORMED);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "manifest-b", 0, NULL, &lease) == PAS_OK);
    if (lease)
        PasReleaseLease(lease);
    /* Registering again republishes a valid manifest. */
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, NULL) == PAS_OK);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "manifest-a", 0, NULL, &lease) == PAS_OK);
    if (lease)
        PasReleaseLease(lease);
    free(ta);
    free(tb);

    /* A stale temporary from an interrupted publication is removed. */
    char stale[512];
    snprintf(name, sizeof name, "%s.tmp", hexa);
    path_in(stale, dir, name);
    CHECK(put_file(stale, "partial", 7));
    CHECK(register_files(catalog, "manifest-a", 1, pa, roles, NULL, NULL) == PAS_OK);
    BPTR left = Lock((CONST_STRPTR)stale, SHARED_LOCK);
    CHECK(!left);
    if (left)
        UnLock(left);
}

static void check_cancel_and_leases(struct PasCatalog *catalog)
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
    CHECK(register_files(catalog, "canceled", 1, paths, roles, &hook, NULL) == PAS_CANCELED);
    CHECK(calls == 2 && entry_count(catalog, &status) == before);
    CHECK(highest_generation() == generation && !has_alias(catalog, "canceled"));

    /* A lease is a snapshot: alias changes do not affect it. */
    char x[512], y[512];
    struct PasPackageId idx, idy;
    CHECK(data_file("lease-x.bin", "lease x", x));
    CHECK(data_file("lease-y.bin", "lease y", y));
    const char *px[] = {x}, *py[] = {y};
    CHECK(register_files(catalog, "leased", 1, px, roles, NULL, &idx) == PAS_OK);
    CHECK(register_files(catalog, "lease-other", 1, py, roles, NULL, &idy) == PAS_OK);
    struct PasLease *lease;
    CHECK(PasResolve(catalog, (CONST_STRPTR) "leased", 0, NULL, &lease) == PAS_OK);
    CHECK(PasSetAlias(catalog, (CONST_STRPTR) "leased", &idy, 0) == PAS_EXISTS);
    CHECK(PasSetAlias(catalog, (CONST_STRPTR) "leased", &idy, PAS_ALIAS_REPLACE) == PAS_OK);
    if (lease) {
        struct PasPackageInfo info = {sizeof(info)};
        struct PasFileInfo f = {sizeof(f)};
        CHECK(PasGetPackageInfo(lease, &info) == PAS_OK && !memcmp(info.id.digest, idx.digest, 32));
        CHECK(PasGetFileInfo(lease, 0, &f) == PAS_OK && strstr((char *)f.path, "lease-x.bin"));
        PasReleaseLease(lease);
    }
    struct PasLease *now;
    CHECK(PasResolve(catalog, (CONST_STRPTR) "leased", 0, NULL, &now) == PAS_OK);
    if (now) {
        struct PasPackageInfo info = {sizeof(info)};
        CHECK(PasGetPackageInfo(now, &info) == PAS_OK && !memcmp(info.id.digest, idy.digest, 32));
        PasReleaseLease(now);
    }
    /* The previous package remains, by id, in the enumeration. */
    struct PasEnumeration *list;
    CHECK(PasEnumerate(catalog, &list) == PAS_OK);
    if (list) {
        struct PasEntry e = {sizeof(e)};
        int unnamed = 0;
        for (ULONG i = 0; PasGetEntry(list, i, &e) == PAS_OK; ++i)
            unnamed |= !e.alias && !memcmp(e.id.digest, idx.digest, 32);
        CHECK(unnamed);
        PasFreeEnumeration(list);
    }
    CHECK(PasReleaseLease(NULL) == PAS_INVALID);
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
    struct TagItem tags[] = {{PASA_Root, (IPTR)root}, {TAG_DONE, 0}};
    struct PasCatalog *catalog;
    if (PasOpenCatalog(tags, &catalog) != PAS_OK) {
        w->failures = 100;
    } else {
        for (int i = 0; i < 8; ++i) {
            char name[64], path[512], content[64];
            snprintf(name, sizeof name, "w%d-%d", w->id, i);
            snprintf(content, sizeof content, "worker %d file %d", w->id, i);
            path_in(path, data, name);
            if (!put_file(path, content, (ULONG)strlen(content)) ||
                register_one(catalog, name, path) != PAS_OK)
                ++w->failures;
        }
        PasCloseCatalog(catalog);
    }
    Forbid();
    w->done = 1;
    Signal(w->parent, SIGBREAKF_CTRL_F);
}

static void check_concurrency(struct PasCatalog *catalog)
{
    struct Worker workers[2] = {{1, 0, 0, FindTask(NULL)}, {2, 0, 0, FindTask(NULL)}};
    for (int k = 0; k < 2; ++k) {
        struct Process *p = CreateNewProcTags(NP_Entry, (IPTR)worker_entry, NP_Name, (IPTR) "pasworker",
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
    struct TagItem tags[] = {{PASA_Root, (IPTR)root}, {TAG_DONE, 0}};
    struct PasCatalog *catalog;
    struct PasLease *lease = NULL;
    CHECK(PasOpenCatalog(tags, &catalog) == PAS_OK);
    CHECK(PasResolve(catalog, (CONST_STRPTR) "manifest-b", 0, NULL, &lease) == PAS_OK);
    PasCloseCatalog(catalog);
    struct Library *base = PassarelaBase;
    CloseLibrary(base);
    Forbid();
    struct Library *found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)PASSARELA_NAME);
    if (found)
        RemLibrary(found);
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)PASSARELA_NAME);
    Permit();
    CHECK(found == base);
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    CHECK(PassarelaBase == base);
    if (lease)
        CHECK(PasReleaseLease(lease) == PAS_OK);
    CloseLibrary(PassarelaBase);
    Forbid();
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)PASSARELA_NAME);
    if (found)
        RemLibrary(found);
    found = (struct Library *)FindName(&SysBase->LibList, (CONST_STRPTR)PASSARELA_NAME);
    Permit();
    CHECK(found == NULL);
    PassarelaBase = NULL;
}

int main(void)
{
    IPTR args[2] = {0};
    struct RDArgs *rd = ReadArgs((CONST_STRPTR) "ROOT/A,DATA/A", args, NULL);
    if (!rd) {
        PrintFault(IoErr(), (CONST_STRPTR) "pascheck");
        return RETURN_FAIL;
    }
    setvbuf(stdout, NULL, _IONBF, 0); /* keep output up to a crash */
    snprintf(root, sizeof root, "%s", (char *)args[0]);
    snprintf(data, sizeof data, "%s", (char *)args[1]);
    FreeArgs(rd);

    CHECK(pas_check_sha256_vectors() == 0); /* mbedcrypto from the pair's SDK */
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    CHECK(PassarelaBase != NULL);
    if (!PassarelaBase)
        return RETURN_FAIL;
    struct PasCatalog *catalog;
    struct TagItem missing[] = {{PASA_Root, (IPTR) "NoSuchVolume:"}, {TAG_DONE, 0}};
    CHECK(PasOpenCatalog(missing, &catalog) == PAS_UNAVAILABLE);
    struct TagItem tags[] = {{PASA_Root, (IPTR)root}, {TAG_DONE, 0}};
    CHECK(PasOpenCatalog(tags, &catalog) == PAS_OK);
    if (catalog) {
        LONG status;
        CHECK(entry_count(catalog, &status) == 0 && status == PAS_OK); /* empty catalog */
        check_register_resolve(catalog);
        printf("step register-resolve failures=%d\n", failures);
        check_assess_without_engine(catalog);
        printf("step assess-without-engine failures=%d\n", failures);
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
        PasCloseCatalog(catalog);
    }
    check_expunge();
    printf("step expunge failures=%d\n", failures);
    if (failures) {
        printf("pascheck=fail (%d)\n", failures);
        return RETURN_FAIL;
    }
    printf("pascheck=pass\n");
    return RETURN_OK;
}
