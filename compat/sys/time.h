/* Minimal POSIX <sys/time.h> shim for MSVC */
#ifndef DOOM_COMPAT_SYS_TIME_H
#define DOOM_COMPAT_SYS_TIME_H
/* winsock2.h already defines struct timeval; reuse it when present */
#ifndef _WINSOCK2API_
struct timeval {
    long tv_sec;
    long tv_usec;
};
#endif
struct timezone {
    int tz_minuteswest;
    int tz_dsttime;
};
int gettimeofday(struct timeval *tp, struct timezone *tzp);
#endif
