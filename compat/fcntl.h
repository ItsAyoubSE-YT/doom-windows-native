/* Minimal POSIX <fcntl.h> shim for MSVC.
   Values match the MSVC CRT _O_* flags (see ucrt/fcntl.h). */
#ifndef DOOM_COMPAT_FCNTL_H
#define DOOM_COMPAT_FCNTL_H
#include <io.h>

#define O_RDONLY 0x0000
#define O_WRONLY 0x0001
#define O_RDWR   0x0002
#define O_APPEND 0x0008
#define O_CREAT  0x0100
#define O_TRUNC  0x0200
#define O_EXCL   0x0400
#define O_TEXT   0x4000
#define O_BINARY 0x8000

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

#define open   _open
#define close  _close
#define read   _read
#define write  _write
#define lseek  _lseek
#define access _access
#endif
