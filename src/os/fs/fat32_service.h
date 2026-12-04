#ifndef OS_FAT32_SERVICE_H
#define OS_FAT32_SERVICE_H
/* Synchronous read-only command service. The readiness flag belongs to the caller. */
int fs_command(const char *s, unsigned *storage_ready, int (*available)(void));
#endif
