/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* Force-included into every unmodified engine translation unit so the 1993
   C code compiles with MSVC without editing a single line of id's engine.
   Kept to plain macros: no headers that would declare POSIX names (open,
   close, read, write) and collide with DOOM's own enum values. */
#ifndef DOOM_WIN_COMPAT_H
#define DOOM_WIN_COMPAT_H

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#ifndef _CRT_DECLARE_NONSTDC_NAMES
#define _CRT_DECLARE_NONSTDC_NAMES 0
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <stdlib.h>
#include <string.h>
#include <malloc.h>

/* r_data.c calls alloca() without including <alloca.h> unless LINUX is set */
#ifndef alloca
#define alloca _alloca
#endif

#define strcasecmp   _stricmp
#define strncasecmp  _strnicmp
#define mkdir(p, m)  _mkdir(p)
#define chdir(p)     _chdir(p)
#define getcwd(p, n) _getcwd(p, n)
#define unlink(p)    _unlink(p)

#endif
