#include "sqlite_catalog.h"

#include <stdlib.h>

#define CATALOG_APPLICATION_ID 1346458433 /* PASA */
#define CATALOG_VERSION 1

static const char create_schema[] =
    "PRAGMA application_id=1346458433;"
    "PRAGMA user_version=1;"
    "CREATE TABLE packages("
    " id BLOB PRIMARY KEY CHECK(length(id)=32),"
    " manifest TEXT NOT NULL CHECK(length(manifest) BETWEEN 1 AND 65536)"
    ") WITHOUT ROWID, STRICT;"
    "CREATE TABLE placements("
    " package BLOB NOT NULL REFERENCES packages(id) ON DELETE CASCADE,"
    " id BLOB NOT NULL CHECK(length(id)=32),"
    " source TEXT NOT NULL CHECK(source='local-reference'),"
    " owner TEXT NOT NULL CHECK(owner='external'),"
    " days INTEGER NOT NULL, minute INTEGER NOT NULL, tick INTEGER NOT NULL,"
    " PRIMARY KEY(package,id)"
    ") WITHOUT ROWID, STRICT;"
    "CREATE TABLE components("
    " package BLOB NOT NULL,"
    " placement BLOB NOT NULL,"
    " ordinal INTEGER NOT NULL CHECK(ordinal BETWEEN 0 AND 255),"
    " location TEXT NOT NULL CHECK(length(location) BETWEEN 1 AND 1024),"
    " days INTEGER NOT NULL, minute INTEGER NOT NULL, tick INTEGER NOT NULL,"
    " integrity INTEGER NOT NULL CHECK(integrity BETWEEN 0 AND 2),"
    " verified_days INTEGER NOT NULL, verified_minute INTEGER NOT NULL, verified_tick INTEGER NOT NULL,"
    " PRIMARY KEY(package,placement,ordinal),"
    " FOREIGN KEY(package,placement) REFERENCES placements(package,id) ON DELETE CASCADE"
    ") WITHOUT ROWID, STRICT;"
    "CREATE TABLE aliases("
    " name TEXT PRIMARY KEY COLLATE NOCASE CHECK(length(name) BETWEEN 1 AND 128),"
    " package BLOB NOT NULL REFERENCES packages(id)"
    ") WITHOUT ROWID, STRICT;"
    "CREATE INDEX aliases_package ON aliases(package);"
    "CREATE INDEX components_location ON components(location COLLATE NOCASE);";

static int status_for(int rc)
{
    switch (rc & 255) {
    case SQLITE_OK: return PAS_OK;
    case SQLITE_NOMEM: return PAS_NO_MEMORY;
    case SQLITE_BUSY:
    case SQLITE_LOCKED: return PAS_BUSY;
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB: return PAS_MALFORMED;
    case SQLITE_TOOBIG: return PAS_LIMIT;
    case SQLITE_CANTOPEN: return PAS_UNAVAILABLE;
    default: return PAS_IO;
    }
}

static int read_integer(sqlite3 *db, const char *sql, int *value)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc == SQLITE_OK) {
        rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
            *value = sqlite3_column_int(stmt, 0);
            rc = SQLITE_OK;
        }
    }
    sqlite3_finalize(stmt);
    return rc;
}

static int finish(sqlite3 *db, int status)
{
    if (status == PAS_OK) {
        status = status_for(sqlite3_exec(db, "COMMIT", NULL, NULL, NULL));
        if (status == PAS_OK)
            return PAS_OK;
    }
    sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
    return status;
}

int pas_sql_catalog_prepare(sqlite3 *db, int create)
{
    if (!db || !sqlite3_get_autocommit(db))
        return PAS_INVALID;
    sqlite3_limit(db, SQLITE_LIMIT_LENGTH, PAS_MANIFEST_MAX_BYTES + PAS_PATH_MAX + 1024);
    int rc = sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, NULL);
    if (rc == SQLITE_OK)
        rc = sqlite3_exec(db, "PRAGMA trusted_schema=OFF; PRAGMA foreign_keys=ON;",
                          NULL, NULL, NULL);
    int app = 0, version = 0;
    if (rc == SQLITE_OK)
        rc = read_integer(db, "PRAGMA application_id", &app);
    if (rc == SQLITE_OK)
        rc = read_integer(db, "PRAGMA user_version", &version);
    if (rc != SQLITE_OK)
        return status_for(rc);
    if (app == CATALOG_APPLICATION_ID)
        return version == CATALOG_VERSION ? PAS_OK : PAS_UNSUPPORTED;
    if (app || version || !create)
        return PAS_UNSUPPORTED;

    int objects = 0;
    rc = read_integer(db, "SELECT count(*) FROM sqlite_schema", &objects);
    if (rc != SQLITE_OK)
        return status_for(rc);
    if (objects)
        return PAS_UNSUPPORTED;
    rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    if (rc != SQLITE_OK)
        return status_for(rc);
    return finish(db, status_for(sqlite3_exec(db, create_schema, NULL, NULL, NULL)));
}

static int step_write(sqlite3_stmt *stmt)
{
    int rc = sqlite3_step(stmt);
    return rc == SQLITE_DONE ? SQLITE_OK : rc;
}

static int bind_id(sqlite3_stmt *stmt, int slot, const uint8_t *id)
{
    return sqlite3_bind_blob(stmt, slot, id, PAS_DIGEST_BYTES, SQLITE_STATIC);
}

static int put_package(sqlite3 *db, const uint8_t *id, const char *manifest, int bytes)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "INSERT INTO packages VALUES(?1,?2) ON CONFLICT(id) DO NOTHING", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, id);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 2, manifest, bytes, SQLITE_STATIC);
    if (rc == SQLITE_OK)
        rc = step_write(stmt);
    sqlite3_finalize(stmt);
    return rc;
}

static int bind_date(sqlite3_stmt *stmt, int slot, struct pas_date date)
{
    int rc = sqlite3_bind_int64(stmt, slot, date.days);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_int64(stmt, slot + 1, date.minute);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_int64(stmt, slot + 2, date.tick);
    return rc;
}

static int put_placement(sqlite3 *db, const uint8_t *package, const uint8_t *placement,
                         struct pas_date registered)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "INSERT INTO placements VALUES(?1,?2,'local-reference','external',?3,?4,?5)"
        " ON CONFLICT(package,id) DO NOTHING", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, package);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, placement);
    if (rc == SQLITE_OK)
        rc = bind_date(stmt, 3, registered);
    if (rc == SQLITE_OK)
        rc = step_write(stmt);
    sqlite3_finalize(stmt);
    return rc;
}

static int put_locations(sqlite3 *db, const uint8_t *id, const uint8_t *placement,
                         const struct pas_location_rec *locations, unsigned count)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "INSERT INTO components VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11)"
        " ON CONFLICT(package,placement,ordinal) DO UPDATE SET days=excluded.days,"
        " minute=excluded.minute,tick=excluded.tick,integrity=excluded.integrity,"
        " verified_days=excluded.verified_days,verified_minute=excluded.verified_minute,"
        " verified_tick=excluded.verified_tick", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, id);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, placement);
    for (unsigned i = 0; rc == SQLITE_OK && i < count; ++i) {
        const struct pas_location_rec *loc = &locations[i];
        rc = sqlite3_bind_int(stmt, 3, (int)i);
        if (rc == SQLITE_OK)
            rc = sqlite3_bind_text(stmt, 4, loc->path, -1, SQLITE_STATIC);
        if (rc == SQLITE_OK)
            rc = bind_date(stmt, 5, loc->date);
        if (rc == SQLITE_OK)
            rc = sqlite3_bind_int(stmt, 8, loc->integrity);
        if (rc == SQLITE_OK)
            rc = bind_date(stmt, 9, loc->verified);
        if (rc == SQLITE_OK)
            rc = step_write(stmt);
        if (rc == SQLITE_OK)
            rc = sqlite3_reset(stmt);
    }
    sqlite3_finalize(stmt);
    return rc;
}

static int make_placement(const struct pas_manifest *manifest,
                          const struct pas_location_rec *locations, uint8_t *placement)
{
    for (unsigned i = 0; i < manifest->file_count; ++i) {
        const struct pas_location_rec *loc = &locations[i];
        if (!pas_valid_path(loc->path) || loc->size != manifest->files[i].size ||
            pas_digest_compare(loc->artifact, manifest->files[i].sha256) ||
            loc->integrity < PAS_INTEGRITY_UNVERIFIED || loc->integrity > PAS_INTEGRITY_MISMATCH)
            return PAS_INVALID;
    }
    pas_sha256_ctx ctx;
    if (pas_sha256_init(&ctx) != 0)
        return PAS_IO;
    int status = PAS_OK;
    for (unsigned i = 0; i < manifest->file_count; ++i) {
        const char *path = locations[i].path;
        if (pas_sha256_update(&ctx, path, pas_strnlen(path, PAS_PATH_MAX) + 1) != 0) {
            status = PAS_IO;
            break;
        }
    }
    if (status == PAS_OK && pas_sha256_final(&ctx, placement) != 0)
        status = PAS_IO;
    pas_sha256_free(&ctx);
    return status;
}

static int put_alias(sqlite3 *db, const char *alias, const uint8_t *id)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "INSERT INTO aliases VALUES(?1,?2) ON CONFLICT(name) DO UPDATE SET"
        " name=aliases.name WHERE aliases.package=excluded.package", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 1, alias, -1, SQLITE_STATIC);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, id);
    if (rc == SQLITE_OK)
        rc = step_write(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_OK && sqlite3_changes(db) == 0)
        return PAS_EXISTS;
    return status_for(rc);
}

int pas_sql_register(sqlite3 *db, const char *alias, const struct pas_manifest *manifest,
                     const struct pas_location_rec *locations, struct pas_date registered,
                     uint8_t id[PAS_DIGEST_BYTES])
{
    if (!db || !id || !locations || !manifest || !pas_valid_alias(alias))
        return PAS_INVALID;
    size_t size = pas_manifest_write(manifest, NULL, 0);
    if (!size || size > PAS_MANIFEST_MAX_BYTES)
        return PAS_INVALID;
    uint8_t placement[PAS_DIGEST_BYTES];
    int status = make_placement(manifest, locations, placement);
    if (status != PAS_OK)
        return status;
    char *text = malloc(size + 1);
    if (!text)
        return PAS_NO_MEMORY;
    uint8_t candidate[PAS_DIGEST_BYTES];
    pas_manifest_write(manifest, text, size + 1);
    if (pas_sha256(text, size, candidate) != 0) {
        free(text);
        return PAS_IO;
    }

    int rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    status = status_for(rc);
    if (rc == SQLITE_OK) {
        rc = put_package(db, candidate, text, (int)size);
        if (rc == SQLITE_OK)
            rc = put_placement(db, candidate, placement, registered);
        if (rc == SQLITE_OK)
            rc = put_locations(db, candidate, placement, locations, manifest->file_count);
        status = rc == SQLITE_OK ? put_alias(db, alias, candidate) : status_for(rc);
        status = finish(db, status);
    }
    if (status == PAS_OK)
        pas_copy(id, candidate, sizeof(candidate));
    free(text);
    return status;
}

static int read_package(sqlite3 *db, const char *key, struct pas_sql_package *result)
{
    uint8_t id[PAS_DIGEST_BYTES];
    int by_id = pas_is_digest_text(key);
    if (!by_id && !pas_valid_alias(key))
        return PAS_INVALID;
    sqlite3_stmt *stmt = NULL;
    const char *sql = by_id
        ? "SELECT id,manifest,NULL FROM packages WHERE id=?1"
        : "SELECT p.id,p.manifest,a.name FROM aliases a JOIN packages p ON p.id=a.package WHERE a.name=?1";
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc == SQLITE_OK && by_id) {
        pas_hex_decode(key, PAS_DIGEST_HEX, id);
        rc = bind_id(stmt, 1, id);
    } else if (rc == SQLITE_OK) {
        rc = sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);
    }
    if (rc == SQLITE_OK)
        rc = sqlite3_step(stmt);
    int status = rc == SQLITE_DONE ? PAS_NOT_FOUND : status_for(rc);
    if (rc == SQLITE_ROW) {
        const char *alias = (const char *)sqlite3_column_text(stmt, 2);
        int alias_bytes = sqlite3_column_bytes(stmt, 2);
        result->alias[0] = 0;
        const void *digest = sqlite3_column_blob(stmt, 0);
        const void *manifest = sqlite3_column_blob(stmt, 1);
        int size = sqlite3_column_bytes(stmt, 1);
        status = PAS_MALFORMED;
        if (digest && sqlite3_column_bytes(stmt, 0) == PAS_DIGEST_BYTES &&
            manifest && size > 0 && (unsigned)size <= PAS_MANIFEST_MAX_BYTES &&
            (by_id || (alias && alias_bytes > 0 && (unsigned)alias_bytes <= PAS_ALIAS_MAX &&
                       pas_strnlen(alias, (size_t)alias_bytes) == (size_t)alias_bytes && pas_valid_alias(alias)))) {
            if (alias)
                pas_copy(result->alias, alias, (size_t)alias_bytes + 1);
            uint8_t actual[PAS_DIGEST_BYTES];
            pas_copy(result->id, digest, PAS_DIGEST_BYTES);
            pas_copy(result->manifest, manifest, (size_t)size);
            result->manifest[size] = 0;
            if (pas_sha256(result->manifest, (size_t)size, actual) == 0 &&
                !pas_digest_compare(actual, result->id))
                status = pas_manifest_parse(result->manifest, (size_t)size,
                                            &result->parsed, result->files);
        }
    }
    sqlite3_finalize(stmt);
    return status;
}

static int load_date(sqlite3_stmt *stmt, int col, struct pas_date *date);

static int choose_placement(sqlite3 *db, const uint8_t *choice, struct pas_sql_package *result)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "SELECT id,(SELECT count(*) FROM placements WHERE package=?1),days,minute,tick FROM placements"
        " WHERE package=?1 AND (?2 IS NULL OR id=?2) ORDER BY id LIMIT 1", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, result->id);
    if (rc == SQLITE_OK && choice)
        rc = bind_id(stmt, 2, choice);
    if (rc == SQLITE_OK)
        rc = sqlite3_step(stmt);
    int status = rc == SQLITE_DONE ? PAS_NOT_FOUND : status_for(rc);
    if (rc == SQLITE_ROW) {
        const void *id = sqlite3_column_blob(stmt, 0);
        sqlite3_int64 count = sqlite3_column_int64(stmt, 1);
        status = PAS_MALFORMED;
        if (id && sqlite3_column_bytes(stmt, 0) == PAS_DIGEST_BYTES &&
            count > 0 && count <= UINT32_MAX && load_date(stmt, 2, &result->registered) == PAS_OK) {
            pas_copy(result->placement, id, PAS_DIGEST_BYTES);
            result->placement_count = (unsigned)count;
            status = PAS_OK;
        }
    }
    sqlite3_finalize(stmt);
    return status;
}

static int load_date(sqlite3_stmt *stmt, int col, struct pas_date *date)
{
    sqlite3_int64 days = sqlite3_column_int64(stmt, col);
    sqlite3_int64 minute = sqlite3_column_int64(stmt, col + 1);
    sqlite3_int64 tick = sqlite3_column_int64(stmt, col + 2);
    if (days < 0 || days > UINT32_MAX || minute < 0 || minute > UINT32_MAX ||
        tick < 0 || tick > UINT32_MAX)
        return PAS_MALFORMED;
    *date = (struct pas_date){(uint32_t)days, (uint32_t)minute, (uint32_t)tick};
    return PAS_OK;
}

int pas_sql_resolve(sqlite3 *db, const char *key, const uint8_t *placement,
                    struct pas_sql_package *result)
{
    if (!db || !key || !result)
        return PAS_INVALID;
    int status = read_package(db, key, result);
    if (status == PAS_OK)
        status = choose_placement(db, placement, result);
    if (status != PAS_OK)
        return status;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "SELECT ordinal,location,days,minute,tick,integrity,verified_days,verified_minute,verified_tick"
        " FROM components WHERE package=?1 AND placement=?2 ORDER BY ordinal", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, result->id);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, result->placement);
    unsigned i = 0;
    if (rc == SQLITE_OK) {
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            const char *text = (const char *)sqlite3_column_text(stmt, 1);
            int bytes = sqlite3_column_bytes(stmt, 1);
            if (i >= result->parsed.file_count || sqlite3_column_int(stmt, 0) != (int)i ||
                !text || bytes <= 0 || (unsigned)bytes > PAS_PATH_MAX ||
                pas_strnlen(text, (size_t)bytes) != (size_t)bytes || !pas_valid_path(text)) {
                rc = SQLITE_CORRUPT;
                break;
            }
            struct pas_location_rec *loc = &result->locations[i];
            loc->integrity = sqlite3_column_int(stmt, 5);
            if (loc->integrity < PAS_INTEGRITY_UNVERIFIED || loc->integrity > PAS_INTEGRITY_MISMATCH ||
                load_date(stmt, 2, &loc->date) != PAS_OK ||
                load_date(stmt, 6, &loc->verified) != PAS_OK) {
                rc = SQLITE_CORRUPT;
                break;
            }
            pas_copy(result->paths[i], text, (size_t)bytes + 1);
            loc->path = result->paths[i];
            loc->size = result->files[i].size;
            pas_copy(loc->artifact, result->files[i].sha256, PAS_DIGEST_BYTES);
            ++i;
        }
        if (rc == SQLITE_DONE)
            rc = i == result->parsed.file_count ? SQLITE_OK : SQLITE_CORRUPT;
    }
    sqlite3_finalize(stmt);
    return status_for(rc);
}

int pas_sql_visit_placements(sqlite3 *db, const uint8_t package[PAS_DIGEST_BYTES],
                             pas_sql_placement_visitor visit, void *context)
{
    if (!db || !package || !visit)
        return PAS_INVALID;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "SELECT id FROM placements WHERE package=?1 ORDER BY id", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, package);
    int status = status_for(rc);
    if (rc == SQLITE_OK) {
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            const void *id = sqlite3_column_blob(stmt, 0);
            if (!id || sqlite3_column_bytes(stmt, 0) != PAS_DIGEST_BYTES) {
                status = PAS_MALFORMED;
                break;
            }
            if (visit(id, context)) {
                status = PAS_CANCELED;
                break;
            }
        }
        if (status == PAS_OK && rc != SQLITE_DONE)
            status = status_for(rc);
    }
    sqlite3_finalize(stmt);
    return status;
}

int pas_sql_federate(const struct pas_sql_root *roots, unsigned count, const char *key,
                     struct pas_sql_package *scratch, pas_sql_root_visitor visit, void *context)
{
    if ((!roots && count) || !key || !scratch || !visit ||
        (!pas_valid_alias(key) && !pas_is_digest_text(key)))
        return PAS_INVALID;
    if (count > PAS_SQL_ROOT_LIMIT)
        return PAS_LIMIT;
    for (unsigned i = 0; i < count; ++i) {
        if (!pas_valid_path(roots[i].path) || (roots[i].status == PAS_OK && !roots[i].db))
            return PAS_INVALID;
    }
    for (unsigned i = 0; i < count; ++i) {
        const struct pas_sql_root *root = &roots[i];
        int status = root->status;
        if (status == PAS_OK)
            status = pas_sql_catalog_prepare(root->db, 0);
        if (status == PAS_OK)
            status = pas_sql_resolve(root->db, key, NULL, scratch);
        if (visit(root->path, status, status == PAS_OK ? scratch : NULL, context))
            return PAS_CANCELED;
    }
    return PAS_OK;
}

int pas_sql_visit_aliases(sqlite3 *db, pas_sql_alias_visitor visit, void *context)
{
    if (!db || !visit)
        return PAS_INVALID;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db, "SELECT name,package FROM aliases ORDER BY name",
                                -1, &stmt, NULL);
    int status = status_for(rc);
    if (rc == SQLITE_OK) {
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            const char *alias = (const char *)sqlite3_column_text(stmt, 0);
            int bytes = sqlite3_column_bytes(stmt, 0);
            const void *id = sqlite3_column_blob(stmt, 1);
            if (!alias || bytes <= 0 || (unsigned)bytes > PAS_ALIAS_MAX ||
                pas_strnlen(alias, (size_t)bytes) != (size_t)bytes || !pas_valid_alias(alias) ||
                !id || sqlite3_column_bytes(stmt, 1) != PAS_DIGEST_BYTES) {
                status = PAS_MALFORMED;
                break;
            }
            status = visit(alias, id, context);
            if (status != PAS_OK)
                break;
        }
        if (status == PAS_OK && rc != SQLITE_DONE)
            status = status_for(rc);
    }
    sqlite3_finalize(stmt);
    return status;
}

int pas_sql_set_alias(sqlite3 *db, const char *alias, const uint8_t id[PAS_DIGEST_BYTES], int replace)
{
    if (!db || !id || !pas_valid_alias(alias))
        return PAS_INVALID;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db, "SELECT 1 FROM packages WHERE id=?1", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, id);
    if (rc == SQLITE_OK)
        rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_ROW)
        return rc == SQLITE_DONE ? PAS_NOT_FOUND : status_for(rc);
    if (!replace)
        return put_alias(db, alias, id);

    stmt = NULL;
    rc = sqlite3_prepare_v2(db, "INSERT INTO aliases VALUES(?1,?2)"
                           " ON CONFLICT(name) DO UPDATE SET package=excluded.package", -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 1, alias, -1, SQLITE_STATIC);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, id);
    if (rc == SQLITE_OK)
        rc = step_write(stmt);
    sqlite3_finalize(stmt);
    return status_for(rc);
}

int pas_sql_update_verification(sqlite3 *db, const uint8_t id[PAS_DIGEST_BYTES],
                                const uint8_t placement[PAS_DIGEST_BYTES], unsigned ordinal,
                                const struct pas_location_rec *location)
{
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "UPDATE components SET days=?5,minute=?6,tick=?7,integrity=?8,"
        " verified_days=?9,verified_minute=?10,verified_tick=?11"
        " WHERE package=?1 AND placement=?2 AND ordinal=?3 AND location=?4",
        -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 1, id);
    if (rc == SQLITE_OK)
        rc = bind_id(stmt, 2, placement);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_int(stmt, 3, (int)ordinal);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 4, location->path, -1, SQLITE_STATIC);
    if (rc == SQLITE_OK)
        rc = bind_date(stmt, 5, location->date);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_int(stmt, 8, location->integrity);
    if (rc == SQLITE_OK)
        rc = bind_date(stmt, 9, location->verified);
    if (rc == SQLITE_OK)
        rc = step_write(stmt);
    sqlite3_finalize(stmt);
    return status_for(rc);
}

int pas_sql_check_shared(sqlite3 *db, const char *path, const uint8_t *package,
                         const uint8_t *placement)
{
    sqlite3_stmt *stmt = NULL;
    const char *sql = package && placement
        ? "SELECT 1 FROM components WHERE location=?1 COLLATE NOCASE"
          " AND NOT(package=?2 AND placement=?3) LIMIT 1"
        : "SELECT 1 FROM components WHERE location=?1 COLLATE NOCASE LIMIT 1";
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 1, path, -1, SQLITE_STATIC);
    if (rc == SQLITE_OK && package && placement)
        rc = bind_id(stmt, 2, package);
    if (rc == SQLITE_OK && package && placement)
        rc = bind_id(stmt, 3, placement);
    if (rc == SQLITE_OK)
        rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_ROW)
        return PAS_EXISTS;
    return rc == SQLITE_DONE ? PAS_OK : status_for(rc);
}

int pas_sql_forget_placement(sqlite3 *db, const uint8_t id[PAS_DIGEST_BYTES],
                             const uint8_t placement[PAS_DIGEST_BYTES])
{
    if (!db || !id || !placement)
        return PAS_INVALID;
    int rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    if (rc != SQLITE_OK)
        return status_for(rc);
    static const char *const statements[] = {
        "DELETE FROM placements WHERE package=?1 AND id=?2",
        "DELETE FROM aliases WHERE package=?1 AND NOT EXISTS (SELECT 1 FROM placements WHERE package=?1)",
        "DELETE FROM packages WHERE id=?1 AND NOT EXISTS (SELECT 1 FROM placements WHERE package=?1)",
    };
    int status = PAS_OK;
    for (unsigned i = 0; i < sizeof(statements) / sizeof(statements[0]) && status == PAS_OK; ++i) {
        sqlite3_stmt *stmt = NULL;
        rc = sqlite3_prepare_v2(db, statements[i], -1, &stmt, NULL);
        if (rc == SQLITE_OK)
            rc = bind_id(stmt, 1, id);
        if (rc == SQLITE_OK && i == 0)
            rc = bind_id(stmt, 2, placement);
        if (rc == SQLITE_OK)
            rc = step_write(stmt);
        sqlite3_finalize(stmt);
        status = rc == SQLITE_OK && i == 0 && !sqlite3_changes(db) ? PAS_NOT_FOUND : status_for(rc);
    }
    return finish(db, status);
}

int pas_sql_unregister(sqlite3 *db, const char *alias)
{
    if (!db || !pas_valid_alias(alias))
        return PAS_INVALID;
    int rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    if (rc != SQLITE_OK)
        return status_for(rc);
    sqlite3_stmt *stmt = NULL;
    rc = sqlite3_prepare_v2(db, "DELETE FROM aliases WHERE name=?1 RETURNING package",
                            -1, &stmt, NULL);
    if (rc == SQLITE_OK)
        rc = sqlite3_bind_text(stmt, 1, alias, -1, SQLITE_STATIC);
    if (rc == SQLITE_OK)
        rc = sqlite3_step(stmt);
    int status = rc == SQLITE_DONE ? PAS_NOT_FOUND : status_for(rc);
    uint8_t id[PAS_DIGEST_BYTES];
    if (rc == SQLITE_ROW) {
        const void *value = sqlite3_column_blob(stmt, 0);
        status = PAS_MALFORMED;
        if (value && sqlite3_column_bytes(stmt, 0) == PAS_DIGEST_BYTES) {
            pas_copy(id, value, sizeof(id));
            status = status_for(step_write(stmt));
        }
    }
    sqlite3_finalize(stmt);
    stmt = NULL;
    if (status == PAS_OK) {
        rc = sqlite3_prepare_v2(db,
            "DELETE FROM packages WHERE id=?1 AND NOT EXISTS"
            " (SELECT 1 FROM aliases WHERE package=?1)", -1, &stmt, NULL);
        if (rc == SQLITE_OK)
            rc = bind_id(stmt, 1, id);
        if (rc == SQLITE_OK)
            rc = step_write(stmt);
        status = status_for(rc);
    }
    sqlite3_finalize(stmt);
    return finish(db, status);
}
