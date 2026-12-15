#ifndef PAS_SQLITE_CATALOG_H
#define PAS_SQLITE_CATALOG_H

#include "core.h"
#include <sqlite3.h>

/* The caller owns one connection to one physical root and holds its writer
 * exclusion for the whole operation. These calls neither open model files
 * nor access any other catalog. */
int pas_sql_catalog_prepare(sqlite3 *db, int create);
int pas_sql_register(sqlite3 *db, const char *alias, const struct pas_manifest *manifest,
                     const struct pas_location_rec *locations, struct pas_date registered,
                     uint8_t id[PAS_DIGEST_BYTES]);

/* Manifest and path buffers belong to the caller. No pointer into SQLite
 * survives the call. */
struct pas_sql_package {
    uint8_t id[PAS_DIGEST_BYTES];
    uint8_t placement[PAS_DIGEST_BYTES];
    unsigned placement_count;
    struct pas_date registered;
    char alias[PAS_ALIAS_MAX + 1];
    char manifest[PAS_MANIFEST_MAX_BYTES + 1];
    struct pas_file files[PAS_MANIFEST_MAX_FILES];
    char paths[PAS_MANIFEST_MAX_FILES][PAS_PATH_MAX + 1];
    struct pas_location_rec locations[PAS_MANIFEST_MAX_FILES];
    struct pas_manifest parsed;
};

int pas_sql_resolve(sqlite3 *db, const char *alias_or_id, const uint8_t *placement,
                    struct pas_sql_package *result);
typedef int (*pas_sql_placement_visitor)(const uint8_t id[PAS_DIGEST_BYTES], void *context);
int pas_sql_visit_placements(sqlite3 *db, const uint8_t package[PAS_DIGEST_BYTES],
                             pas_sql_placement_visitor visit, void *context);

#define PAS_SQL_ROOT_LIMIT 32
struct pas_sql_root {
    const char *path;
    sqlite3 *db;
    int status;
};

/* Report each root independently, including absence and unavailability.
 * The result pointer is valid only for the callback, on PAS_OK. */
typedef int (*pas_sql_root_visitor)(const char *root, int status,
                                   const struct pas_sql_package *result, void *context);
int pas_sql_federate(const struct pas_sql_root *roots, unsigned count, const char *alias_or_id,
                     struct pas_sql_package *scratch, pas_sql_root_visitor visit, void *context);
typedef int (*pas_sql_alias_visitor)(const char *alias, const uint8_t id[PAS_DIGEST_BYTES],
                                     void *context);
int pas_sql_visit_aliases(sqlite3 *db, pas_sql_alias_visitor visit, void *context);
int pas_sql_set_alias(sqlite3 *db, const char *alias, const uint8_t id[PAS_DIGEST_BYTES], int replace);
int pas_sql_update_verification(sqlite3 *db, const uint8_t id[PAS_DIGEST_BYTES],
                                const uint8_t placement[PAS_DIGEST_BYTES], unsigned ordinal,
                                const struct pas_location_rec *location);
/* Returns PAS_EXISTS when a path belongs to another placement. */
int pas_sql_check_shared(sqlite3 *db, const char *path, const uint8_t *package,
                         const uint8_t *placement);
int pas_sql_forget_placement(sqlite3 *db, const uint8_t id[PAS_DIGEST_BYTES],
                             const uint8_t placement[PAS_DIGEST_BYTES]);
int pas_sql_unregister(sqlite3 *db, const char *alias);

#endif
