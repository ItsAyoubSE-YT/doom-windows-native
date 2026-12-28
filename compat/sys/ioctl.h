/* Winsock shim for <sys/ioctl.h> */
#ifndef DOOM_COMPAT_SYS_IOCTL_H
#define DOOM_COMPAT_SYS_IOCTL_H
#include <winsock2.h>
#define ioctl(a, b, c) doom_ioctl(a, b, c)
#endif
