/* E4 experiment: a CLI-owned lock around the complete database lifetime. */
#include <dos/dos.h>
#include <proto/dos.h>
#include <sqlite3.h>
#include <string.h>

int pas_probe_strict_vfs(sqlite3_vfs *vfs);
void pas_probe_fail_next_sync(void);
int pas_probe_catalog_action(sqlite3 *db, const char *action);

static int full_path(sqlite3_vfs *vfs, const char *path, int capacity, char *output)
{
    size_t length = strlen(path);
    (void)vfs;
    if (strchr(path, ':') == NULL || length >= (size_t)capacity)
        return SQLITE_CANTOPEN;
    memcpy(output, path, length + 1);
    return SQLITE_OK;
}

static void report(void *unused, int rc, const char *message)
{
    (void)unused;
    Printf((CONST_STRPTR)"sqlite log %ld: %s\n", (LONG)rc, message);
}

LONG PasProbeSqlite(CONST_STRPTR native_path, CONST_STRPTR native_action)
{
    const char *path = (const char *)native_path;
    const char *action = (const char *)native_action;
    const char *marker = "RAM:passarela-sqlite-probe.lock";
    BPTR lock = Lock(marker, EXCLUSIVE_LOCK);
    if (!lock && IoErr() == ERROR_OBJECT_NOT_FOUND) {
        BPTR file = Open(marker, MODE_READWRITE);
        if (file)
            Close(file);
        lock = Lock(marker, EXCLUSIVE_LOCK);
    }
    if (!lock) {
        LONG error = IoErr();
        Printf((CONST_STRPTR)"probe lock unavailable ioerr=%ld\n", error);
        return error == ERROR_OBJECT_IN_USE ? 5 : 20;
    }
    sqlite3_config(SQLITE_CONFIG_LOG, report, NULL);
    sqlite3_initialize();
    sqlite3_vfs vfs;
    if (pas_probe_strict_vfs(&vfs) != SQLITE_OK) {
        UnLock(lock);
        return 20;
    }
    vfs.zName = "aros-probe";
    vfs.xFullPathname = full_path;
    sqlite3_vfs_register(&vfs, 0);
    sqlite3 *db = NULL;
    int rc = sqlite3_open_v2(path, &db, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE, vfs.zName);
    if (rc == SQLITE_OK)
        rc = sqlite3_exec(db, "PRAGMA synchronous=EXTRA;", NULL, NULL, NULL);
    if (rc == SQLITE_OK) {
        if (!strncmp(action, "catalog-", 8)) {
            int status = pas_probe_catalog_action(db, action);
            Printf((CONST_STRPTR)"catalog=%ld\n", (LONG)status);
            rc = status == 0 ? SQLITE_OK : SQLITE_ERROR;
        } else if (strcmp(action, "create") == 0) {
            rc = sqlite3_exec(db, "PRAGMA journal_mode=DELETE;"
                             "CREATE TABLE probe(x); INSERT INTO probe VALUES (7);",
                             NULL, NULL, NULL);
        } else if (strcmp(action, "hold") == 0 || strcmp(action, "interrupt") == 0) {
            int interrupt = strcmp(action, "interrupt") == 0;
            const char *sql = interrupt
                ? "PRAGMA cache_size=5; BEGIN IMMEDIATE; UPDATE probe SET x=8;"
                  "CREATE TABLE spill(payload);"
                  "WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<100)"
                  " INSERT INTO spill SELECT zeroblob(4000) FROM n;"
                : "BEGIN IMMEDIATE; UPDATE probe SET x=8;";
            rc = sqlite3_exec(db, sql, NULL, NULL, NULL);
            BPTR ready = rc == SQLITE_OK ? Open("RAM:sqlite-ready", MODE_NEWFILE) : 0;
            if (ready)
                Close(ready);
            if (ready)
                Delay(interrupt ? 1500 : 250);
        } else if (strcmp(action, "sync-error") == 0) {
            pas_probe_fail_next_sync();
            rc = sqlite3_exec(db, "UPDATE probe SET x=99;", NULL, NULL, NULL);
        } else if (strcmp(action, "read") == 0) {
            rc = sqlite3_exec(db, "SELECT CASE WHEN (SELECT x FROM probe) = 7"
                             " AND NOT EXISTS(SELECT 1 FROM sqlite_master WHERE name='spill')"
                             " THEN 1 ELSE abs(-9223372036854775808) END;",
                             NULL, NULL, NULL);
        } else {
            rc = SQLITE_MISUSE;
        }
    }
    Printf((CONST_STRPTR)"sqlite=%ld %s\n", (LONG)sqlite3_extended_errcode(db), sqlite3_errmsg(db));
    sqlite3_close(db);
    sqlite3_vfs_unregister(&vfs);
    sqlite3_shutdown();
    UnLock(lock);
    return rc == SQLITE_OK ? 0 : 20;
}
