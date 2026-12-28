/* Minimal POSIX <sys/stat.h> shim (engine only reads st_size) */
#ifndef DOOM_COMPAT_SYS_STAT_H
#define DOOM_COMPAT_SYS_STAT_H
struct stat {
    long st_size;
};
int doom_fstat(int fd, struct stat *buf);
#define fstat doom_fstat
#endif
