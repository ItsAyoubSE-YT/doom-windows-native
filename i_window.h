/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* shared between the DirectX 12 video code and the Win32 window code */
#include <stdint.h>

int doom_key(unsigned long vk);           /* Win32 virtual key -> DOOM key */
void doom_post(int type, int d1, int d2, int d3);

int  win_open(int width, int height);
void win_surface(void **hwnd);
void win_size(int *width, int *height);   /* in physical pixels */
void win_pump(void);
void win_toggle_fullscreen(void);
void win_close(void);

extern int win_resized;                   /* set on WM_SIZE, cleared by video */
extern int win_focused;
