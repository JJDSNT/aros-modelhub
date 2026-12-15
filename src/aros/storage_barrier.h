#ifndef PAS_STORAGE_BARRIER_H
#define PAS_STORAGE_BARRIER_H

/* Returns zero on success or the DOS error from the volume handler. */
long pas_sync_parent_volume(const char *path);

#endif
