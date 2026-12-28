/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* Extracts the embedded RCDATA WAD to disk once so id's unmodified file-based
   loader finds it via DOOMWADDIR (Windows equivalent of memfd + ld --wrap). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

void doom_embed_init(void)
{
    HRSRC res = FindResourceA(NULL, MAKEINTRESOURCEA(1), "WAD");
    HGLOBAL h;
    DWORD size, written;
    const unsigned char *data;
    char tmp[MAX_PATH], waddir[MAX_PATH], path[MAX_PATH];
    HANDLE f;

    if (!res) { fprintf(stderr, "doom: embedded WAD missing\n"); exit(1); }
    h = LoadResource(NULL, res);
    if (!h) { fprintf(stderr, "doom: LoadResource failed\n"); exit(1); }
    data = (const unsigned char *)LockResource(h);
    size = SizeofResource(NULL, res);
    if (!data || !size) { fprintf(stderr, "doom: bad embedded WAD\n"); exit(1); }

    if (!GetEnvironmentVariableA("TEMP", tmp, MAX_PATH)) GetTempPathA(MAX_PATH, tmp);
    snprintf(waddir, sizeof waddir, "%s\\doom-embedded", tmp);
    CreateDirectoryA(waddir, NULL);
    snprintf(path, sizeof path, "%s\\doom.wad", waddir);

    f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "doom: cannot unpack the built-in WAD\n");
        exit(1);
    }
    WriteFile(f, data, size, &written, NULL);
    CloseHandle(f);
    if (written != size) { fprintf(stderr, "doom: short WAD write\n"); exit(1); }

    _putenv_s("DOOMWADDIR", waddir);
}
