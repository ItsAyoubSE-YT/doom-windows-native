/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* POSIX-ish shims used by id's untouched linuxdoom-1.10 sources. */
#include <winsock2.h>   /* must come before windows.h */
#include <windows.h>
#include <io.h>
#include "win_compat.h"
#include "compat/sys/time.h"
#include "compat/sys/stat.h"
#include <stdio.h>

static LARGE_INTEGER qpf, qbase;

int gettimeofday(struct timeval *tp, struct timezone *tzp)
{
    LARGE_INTEGER now;
    long long delta, sec, usec;

    if (!qpf.QuadPart) {
        QueryPerformanceFrequency(&qpf);
        QueryPerformanceCounter(&qbase);
    }
    QueryPerformanceCounter(&now);
    delta = now.QuadPart - qbase.QuadPart;
    sec = delta / qpf.QuadPart;
    usec = (delta % qpf.QuadPart) * 1000000LL / qpf.QuadPart;
    if (tp) {
        tp->tv_sec = (long)sec;
        tp->tv_usec = (long)usec;
    }
    if (tzp) {
        tzp->tz_minuteswest = 0;
        tzp->tz_dsttime = 0;
    }
    return 0;
}

int usleep(unsigned int usec)
{
    Sleep((DWORD)((usec + 999) / 1000));
    return 0;
}

int doom_fstat(int fd, struct stat *buf)
{
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    LARGE_INTEGER size;
    if (h == INVALID_HANDLE_VALUE) return -1;
    if (!GetFileSizeEx(h, &size)) return -1;
    if (buf) buf->st_size = (long)size.QuadPart;
    return 0;
}

int doom_socket(int af, int type, int protocol)
{
    static int wsa_started;
    if (!wsa_started) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return -1;
        wsa_started = 1;
    }
    return (int)socket(af, type, protocol);
}

int doom_ioctl(int s, long cmd, void *arg)
{
    return ioctlsocket((SOCKET)s, cmd, (u_long *)arg);
}

char *doom_wsa_strerror(int err)
{
    static char msg[80];
    sprintf(msg, "Winsock error %d", err);
    return msg;
}
