/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* Windows entry point. Sets up HOME (config), saves and default WAD path,
   unpacks an embedded WAD if this is the "doom" build, then runs DOOM. */
#include <windows.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include "doomdef.h"
#include "m_argv.h"
#include "d_main.h"

#ifdef EMBED_WAD
void doom_embed_init(void);
#endif

/* GUI-subsystem exe: there is no console, so stderr errors from id's
   I_Error ("Error: ...") or the embedded-WAD unpacker ("doom: ...") would
   vanish. When stderr is not redirected, log it to a temp file and pop a
   message box at exit if it holds a fatal error. */
static char errlog[MAX_PATH];

static void show_error_log(void)
{
    char buf[4096];
    size_t n;
    FILE *f;

    fflush(stderr);
    f = fopen(errlog, "rb");
    if (!f) return;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    DeleteFileA(errlog);
    if (!n) return;
    buf[n] = 0;
    if (strstr(buf, "Error: ") || strstr(buf, "doom: "))
        MessageBoxA(NULL, buf, "doom-windows-native", MB_OK | MB_ICONERROR);
}

static void setup_error_log(void)
{
    char tmp[MAX_PATH];

    if (_get_osfhandle(_fileno(stderr)) != -1) return;  /* redirected */
    if (!GetTempPathA(sizeof tmp, tmp)) return;
    snprintf(errlog, sizeof errlog, "%sdoom-windows-native-%lu.err",
             tmp, (unsigned long)GetCurrentProcessId());
    if (freopen(errlog, "w", stderr)) atexit(show_error_log);
    else errlog[0] = 0;
}

static int has_parm(const char *name)
{
    int i;
    for (i = 1; i < myargc; i++) if (!_stricmp(myargv[i], name)) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    char exedir[MAX_PATH], savedir[MAX_PATH], dir[MAX_PATH];
    const char *app = getenv("APPDATA");
    const char *home = getenv("HOME");
    const char *wad = getenv("DOOMWADDIR");
    char *p;

    /* Linux has no text-mode I/O; make CRT open()/fopen() binary by default so
       WAD lumps (open/read/lseek in w_wad.c) are not CRLF-translated. */
    _fmode = O_BINARY;
    setup_error_log();

    myargc = argc;
    myargv = argv;
    GetModuleFileNameA(NULL, exedir, MAX_PATH);
    if ((p = strrchr(exedir, '\\'))) *p = 0;

    /* Keep CWD (saves) and ~/.doomrc in a fixed per-user folder, like run.sh */
    if (!app || !*app) app = ".";
    snprintf(savedir, sizeof savedir, "%s\\linuxdoom", app);
    if (!home || !*home) _putenv_s("HOME", savedir);
    CreateDirectoryA(savedir, NULL);

    if (!wad || !*wad) {
        snprintf(dir, sizeof dir, "%s\\wad", exedir);
        _putenv_s("DOOMWADDIR", dir);
    }

    if (!has_parm("-file") && !getenv("DOOMWADDIR_FORCE_CWD")) {
        SetCurrentDirectoryA(savedir);
    }

#ifdef EMBED_WAD
    doom_embed_init();
#endif
    D_DoomMain();
    return 0;
}
