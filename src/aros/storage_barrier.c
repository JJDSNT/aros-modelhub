#include <dos/dosextens.h>
#include <proto/dos.h>
#include <string.h>

#include "storage_barrier.h"

long pas_sync_parent_volume(const char *path)
{
    char parent[1024];
    size_t length = (const char *)FilePart(path) - path;
    if (!length || length >= sizeof(parent))
        return ERROR_INVALID_COMPONENT_NAME;
    memcpy(parent, path, length);
    parent[length] = 0;

    BPTR lock = Lock(parent, SHARED_LOCK);
    if (!lock) {
        LONG error = IoErr();
        return error ? error : ERROR_UNKNOWN;
    }

    struct FileLock *native = BADDR(lock);
    SIPTR result = DoPkt(native->fl_Task, ACTION_FLUSH, 0, 0, 0, 0, 0);
    LONG error = IoErr();
    UnLock(lock);
    if (result == DOSFALSE)
        return error ? error : ERROR_UNKNOWN;
    return 0;
}
