/* Minimal POSIX <unistd.h> shim for MSVC */
#ifndef DOOM_COMPAT_UNISTD_H
#define DOOM_COMPAT_UNISTD_H
#include <io.h>
#include <direct.h>
#include <process.h>

#define R_OK 4
#define W_OK 2
#define X_OK 1
#define F_OK 0

#define access  _access
#define close   _close
#define read    _read
#define write   _write
#define lseek   _lseek
#define getpid  _getpid

int usleep(unsigned int usec);
#endif
