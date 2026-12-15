/* E4 experiment: a CLI-owned lock around the complete database lifetime. */
#include <dos/dos.h>
#include <proto/dos.h>
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>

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
    printf("sqlite log %d: %s\n", rc, message);
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 20;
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
        printf("probe lock unavailable ioerr=%ld\n", (long)error);
        return error == ERROR_OBJECT_IN_USE ? 5 : 20;
    }
    sqlite3_config(SQLITE_CONFIG_LOG, report, NULL);
    sqlite3_initialize();
    sqlite3_vfs *upstream = sqlite3_vfs_find("unix-none");
    if (!upstream) {
        UnLock(lock);
        return 20;
    }
    sqlite3_vfs vfs = *upstream;
    vfs.zName = "aros-probe";
    vfs.xFullPathname = full_path;
    sqlite3_vfs_register(&vfs, 0);
    sqlite3 *db = NULL;
    int rc = sqlite3_open_v2(argv[1], &db, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE, vfs.zName);
    if (rc == SQLITE_OK) {
        if (strcmp(argv[2], "create") == 0) {
            rc = sqlite3_exec(db, "PRAGMA journal_mode=DELETE;"
                             "CREATE TABLE probe(x); INSERT INTO probe VALUES (7);",
                             NULL, NULL, NULL);
        } else if (strcmp(argv[2], "hold") == 0 || strcmp(argv[2], "interrupt") == 0) {
            int interrupt = strcmp(argv[2], "interrupt") == 0;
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
        } else if (strcmp(argv[2], "read") == 0) {
            rc = sqlite3_exec(db, "SELECT CASE WHEN (SELECT x FROM probe) = 7"
                             " AND NOT EXISTS(SELECT 1 FROM sqlite_master WHERE name='spill')"
                             " THEN 1 ELSE abs(-9223372036854775808) END;",
                             NULL, NULL, NULL);
        } else {
            rc = SQLITE_MISUSE;
        }
    }
    printf("sqlite=%d %s\n", rc, sqlite3_errmsg(db));
    sqlite3_close(db);
    sqlite3_vfs_unregister(&vfs);
    UnLock(lock);
    return rc == SQLITE_OK ? 0 : 20;
}
