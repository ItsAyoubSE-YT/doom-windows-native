/* Minimal POSIX <alloca.h> shim for MSVC */
#ifndef DOOM_COMPAT_ALLOCA_H
#define DOOM_COMPAT_ALLOCA_H
#include <malloc.h>
#ifndef alloca
#define alloca _alloca
#endif
#endif
