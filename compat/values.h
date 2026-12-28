/* Minimal POSIX <values.h> shim for MSVC (used for MAXINT/MININT) */
#ifndef DOOM_COMPAT_VALUES_H
#define DOOM_COMPAT_VALUES_H
#include <limits.h>
#ifndef MAXINT
#define MAXINT INT_MAX
#endif
#ifndef MININT
#define MININT INT_MIN
#endif
#ifndef MAXSHORT
#define MAXSHORT SHRT_MAX
#endif
#ifndef MINSHORT
#define MINSHORT SHRT_MIN
#endif
#ifndef MAXLONG
#define MAXLONG LONG_MAX
#endif
#ifndef MINLONG
#define MINLONG LONG_MIN
#endif
#ifndef MAXFLOAT
#define MAXFLOAT 3.40282347e+38F
#endif
#endif
