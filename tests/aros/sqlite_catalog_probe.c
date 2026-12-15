#include <dos/dosextens.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/sqlite_catalog.h"

static int describe(const char *path, struct pas_file *file, struct pas_location_rec *location)
{
    BPTR lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
    if (!lock)
        return PAS_UNAVAILABLE;
    struct FileInfoBlock *info = AllocDosObject(DOS_FIB, NULL);
    if (!info || !Examine(lock, info)) {
        if (info)
            FreeDosObject(DOS_FIB, info);
        UnLock(lock);
        return PAS_IO;
    }
    BPTR handle = OpenFromLock(lock);
    if (!handle) {
        FreeDosObject(DOS_FIB, info);
        UnLock(lock);
        return PAS_IO;
    }
    unsigned char bytes[256];
    LONG length = Read(handle, bytes, sizeof(bytes));
    int status = PAS_IO;
    if (length > 0 && (ULONG)length < sizeof(bytes) && length == info->fib_Size &&
        pas_sha256(bytes, (size_t)length, file->sha256) == 0) {
        file->size = location->size = (uint64_t)length;
        pas_copy(location->artifact, file->sha256, PAS_DIGEST_BYTES);
        location->date = (struct pas_date){info->fib_Date.ds_Days, info->fib_Date.ds_Minute,
                                           info->fib_Date.ds_Tick};
        location->path = path;
        status = PAS_OK;
    } else {
        Printf((CONST_STRPTR)"fixture %s read=%ld size=%ld error=%ld\n",
               path, length, (LONG)info->fib_Size, IoErr());
    }
    FreeDosObject(DOS_FIB, info);
    Close(handle);
    return status;
}

static int register_fixture(sqlite3 *db, const char *action)
{
    const char *paths_a[] = {"E4:set-a/voice.onnx", "E4:set-a/voice.json"};
    const char *paths_b[] = {"E4:set-b/voice.onnx", "E4:set-b/voice.json"};
    const char *paths_conflict[] = {"E4:set-a/other.onnx", "E4:set-a/voice.json"};
    const char *const *paths = strcmp(action, "catalog-add-b") == 0 ? paths_b : paths_a;
    if (strcmp(action, "catalog-conflict") == 0)
        paths = paths_conflict;
    struct pas_file files[] = {
        {.name = "voice.onnx", .role = "weights", .format = "onnx", .format_evidence = PAS_EVIDENCE_DECLARED},
        {.name = "voice.json", .role = "config"},
    };
    struct pas_manifest manifest = {
        .modality = "speech-synthesis", .license = "MIT", .provenance = "Synthetic qualification fixture",
        .file_count = 2, .files = files,
    };
    struct pas_location_rec locations[2] = {{0}};
    for (unsigned i = 0; i < 2; ++i) {
        int status = describe(paths[i], &files[i], &locations[i]);
        if (status != PAS_OK)
            return status;
    }

    struct DateStamp now;
    DateStamp(&now);
    struct pas_date registered = {now.ds_Days, now.ds_Minute, now.ds_Tick};
    uint8_t id[PAS_DIGEST_BYTES];
    const char *alias = strcmp(action, "catalog-alias") == 0 ? "also-voice" : "voice";
    int status = pas_sql_register(db, alias, &manifest, locations, registered, id);
    if (status == PAS_IO)
        Printf((CONST_STRPTR)"SQLite registration error: %s\n", sqlite3_errmsg(db));
    if (status == PAS_OK) {
        char hex[PAS_DIGEST_HEX + 1];
        pas_hex_encode(id, hex);
        Printf((CONST_STRPTR)"package=%s\n", hex);
    }
    return status;
}

struct placement_check {
    uint8_t ids[2][PAS_DIGEST_BYTES];
    unsigned count;
};

static int collect_placement(const uint8_t id[PAS_DIGEST_BYTES], void *context)
{
    struct placement_check *check = context;
    if (check->count == 2)
        return 1;
    pas_copy(check->ids[check->count++], id, PAS_DIGEST_BYTES);
    return 0;
}

static int read_fixture(sqlite3 *db, const char *alias)
{
    struct pas_sql_package *package = malloc(sizeof(*package));
    if (!package)
        return PAS_NO_MEMORY;
    int status = pas_sql_resolve(db, alias, NULL, package);
    if (status == PAS_OK) {
        char hex[PAS_DIGEST_HEX + 1];
        pas_hex_encode(package->id, hex);
        const char *first = package->paths[0];
        const char *second = package->paths[1];
        const char *first_slash = strchr(first, '/');
        const char *second_slash = strchr(second, '/');
        if (package->parsed.file_count != 2 || !first_slash || !second_slash ||
            first_slash - first != second_slash - second ||
            strncmp(first, second, (size_t)(first_slash - first)) ||
            strcmp(package->files[0].role, "weights") || strcmp(package->files[1].role, "config") ||
            strcmp(package->parsed.license, "MIT")) {
            status = PAS_MALFORMED;
        } else {
            Printf((CONST_STRPTR)"package=%s placements=%ld weights=%s config=%s\n",
                   hex, (LONG)package->placement_count, first, second);
            struct placement_check choices = {0};
            status = pas_sql_visit_placements(db, package->id, collect_placement, &choices);
            if (status == PAS_OK && choices.count != package->placement_count)
                status = PAS_MALFORMED;
            unsigned seen = 0;
            for (unsigned i = 0; status == PAS_OK && i < choices.count; ++i) {
                status = pas_sql_resolve(db, hex, choices.ids[i], package);
                if (status != PAS_OK)
                    break;
                if (!strcmp(package->paths[0], "E4:set-a/voice.onnx") &&
                    !strcmp(package->paths[1], "E4:set-a/voice.json"))
                    seen |= 1;
                else if (!strcmp(package->paths[0], "E4:set-b/voice.onnx") &&
                         !strcmp(package->paths[1], "E4:set-b/voice.json"))
                    seen |= 2;
                else
                    status = PAS_MALFORMED;
            }
            if (status == PAS_OK && seen != (choices.count == 2 ? 3u : 1u))
                status = PAS_MALFORMED;
        }
    }
    free(package);
    return status;
}

static int report_root(const char *root, int status, const struct pas_sql_package *package,
                       void *unused)
{
    (void)unused;
    Printf((CONST_STRPTR)"root=%s status=%ld placements=%ld\n", root, (LONG)status,
           package ? (LONG)package->placement_count : 0L);
    return 0;
}

static int probe_federation(sqlite3 *db)
{
    sqlite3 *other = NULL;
    int rc = sqlite3_open_v2("E4:catalog-b/catalog.db", &other, SQLITE_OPEN_READONLY, "aros-probe");
    struct pas_sql_root roots[] = {
        {"E4:catalog-a", db, PAS_OK},
        {"E4:catalog-b", other, rc == SQLITE_OK ? PAS_OK : PAS_UNAVAILABLE},
        {"Offline:catalog", NULL, PAS_UNAVAILABLE},
    };
    struct pas_sql_package *scratch = malloc(sizeof(*scratch));
    int status = scratch ? pas_sql_federate(roots, 3, "voice", scratch, report_root, NULL) : PAS_NO_MEMORY;
    free(scratch);
    sqlite3_close(other);
    return status;
}

static int report_retained_files(void)
{
    const char *paths[] = {
        "E4:set-a/voice.onnx", "E4:set-a/voice.json", "E4:set-b/voice.onnx", "E4:set-b/voice.json",
    };
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        struct pas_file file = {0};
        struct pas_location_rec location = {0};
        int status = describe(paths[i], &file, &location);
        if (status != PAS_OK)
            return status;
        char hex[PAS_DIGEST_HEX + 1];
        pas_hex_encode(file.sha256, hex);
        Printf((CONST_STRPTR)"retained=%s sha256=%s\n", paths[i], hex);
    }
    return PAS_OK;
}

int pas_probe_catalog_action(sqlite3 *db, const char *action)
{
    if (strcmp(action, "catalog-foreign") == 0 &&
        sqlite3_exec(db, "CREATE TABLE foreign_data(value)", NULL, NULL, NULL) != SQLITE_OK)
        return PAS_IO;
    int create = strcmp(action, "catalog-add-a") == 0 || strcmp(action, "catalog-foreign") == 0;
    int status = pas_sql_catalog_prepare(db, create);
    if (status != PAS_OK)
        return status;
    if (strcmp(action, "catalog-retained") == 0)
        return report_retained_files();
    if (strcmp(action, "catalog-federate") == 0)
        return probe_federation(db);
    if (strcmp(action, "catalog-read") == 0)
        return read_fixture(db, "VOICE");
    if (strcmp(action, "catalog-read-alias") == 0)
        return read_fixture(db, "also-voice");
    if (strcmp(action, "catalog-unregister") == 0)
        return pas_sql_unregister(db, "voice");
    if (strcmp(action, "catalog-unregister-alias") == 0)
        return pas_sql_unregister(db, "also-voice");
    return register_fixture(db, action);
}
