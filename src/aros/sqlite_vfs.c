/* Native barriers for the pinned SQLite Unix file operations. */
#include "sqlite3.c"

#include "storage_barrier.h"

static int sync_parent(const char *path)
{
    long error = pas_sync_parent_volume(path);
    if (!error)
        return SQLITE_OK;
    sqlite3_log(SQLITE_IOERR_DIR_FSYNC, "ACTION_FLUSH %s: DOS error %ld", path, error);
    return SQLITE_IOERR_DIR_FSYNC;
}

#ifdef PAS_SQLITE_TEST
static int fail_next_sync;

void pas_probe_fail_next_sync(void)
{
    fail_next_sync = 1;
}
#endif

static int strict_sync(sqlite3_file *file, int flags)
{
    unixFile *native = (unixFile *)file;
    int full = (flags & 0x0f) == SQLITE_SYNC_FULL;
    if (full_fsync(native->h, full, (flags & SQLITE_SYNC_DATAONLY) != 0))
        return unixLogError(SQLITE_IOERR_FSYNC, "full_fsync", native->zPath);

    /* The native volume barrier commits both dirty file data and namespace
       changes. Never take the Unix directory-sync error fallback. */
#ifdef PAS_SQLITE_TEST
    if (fail_next_sync) {
        fail_next_sync = 0;
        return sync_parent("SYS:unsupported.db");
    }
#endif
    return native->zPath ? sync_parent(native->zPath) : SQLITE_IOERR_DIR_FSYNC;
}

static int strict_delete(sqlite3_vfs *vfs, const char *path, int directory_sync)
{
    int rc = unixDelete(vfs, path, 0);
    return rc == SQLITE_OK && (directory_sync & 1) ? sync_parent(path) : rc;
}

static sqlite3_io_methods strict_methods;

static int strict_open(sqlite3_vfs *vfs, const char *path, sqlite3_file *file,
                       int flags, int *out_flags)
{
    /* Refuse a persistent writer before it can create a database on a
       volume with no working synchronization operation. */
    if (path && (flags & SQLITE_OPEN_MAIN_DB) && (flags & SQLITE_OPEN_READWRITE)) {
        int rc = sync_parent(path);
        if (rc != SQLITE_OK)
            return rc;
    }
    int rc = unixOpen(vfs, path, file, flags, out_flags);
    if (rc == SQLITE_OK)
        file->pMethods = &strict_methods;
    return rc;
}

int pas_sqlite_vfs(sqlite3_vfs *vfs)
{
    sqlite3_vfs *upstream = sqlite3_vfs_find("unix-none");
    if (!upstream)
        return SQLITE_NOTFOUND;
    strict_methods = nolockIoMethods;
    strict_methods.xSync = strict_sync;
    *vfs = *upstream;
    vfs->xOpen = strict_open;
    vfs->xDelete = strict_delete;
    return SQLITE_OK;
}
