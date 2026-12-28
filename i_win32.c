/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* Win32 window and input backend. Posts DOOM events from the native window. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#undef false
#undef true
#include "doomtype.h"
#include "doomstat.h"
#include "d_event.h"
#include "m_argv.h"
#include "i_system.h"
#include "i_window.h"

static HWND hwnd;
static int winw = 960, winh = 720;
static int mbuttons;
int win_resized;
int win_focused;
static WINDOWPLACEMENT prevplace = { sizeof(WINDOWPLACEMENT) };

int doom_key(unsigned long vk)
{
    if (vk >= VK_F1 && vk <= VK_F10) return 0x80 + 0x3b + (int)(vk - VK_F1);
    switch (vk) {
    case VK_LEFT:     return 0xac;
    case VK_RIGHT:    return 0xae;
    case VK_UP:       return 0xad;
    case VK_DOWN:     return 0xaf;
    case VK_ESCAPE:   return 27;
    case VK_RETURN:   return 13;
    case VK_TAB:      return 9;
    case VK_F11:      return 0x80 + 0x57;
    case VK_F12:      return 0x80 + 0x58;
    case VK_BACK:     return 127;
    case VK_DELETE:   return 127;
    case VK_PAUSE:    return 0xff;
    case VK_OEM_PLUS: return '=';
    case VK_ADD:      return '=';
    case VK_OEM_MINUS:return '-';
    case VK_SUBTRACT: return '-';
    case VK_SHIFT:    return 0x80 + 0x36;
    case VK_CONTROL:  return 0x80 + 0x1d;
    case VK_MENU:     return 0x80 + 0x38;
    }
    if (vk >= 'A' && vk <= 'Z') return (int)(vk - 'A' + 'a');
    if (vk >= '0' && vk <= '9') return (int)vk;
    if (vk == VK_SPACE) return ' ';
    if (vk == VK_OEM_1) return ';';
    if (vk == VK_OEM_COMMA) return ',';
    if (vk == VK_OEM_PERIOD) return '.';
    if (vk == VK_OEM_2) return '/';
    if (vk == VK_OEM_3) return '`';
    if (vk == VK_OEM_4) return '[';
    if (vk == VK_OEM_5) return '\\';
    if (vk == VK_OEM_6) return ']';
    if (vk == VK_OEM_7) return '\'';
    return 0;
}

static int xlatekey(WPARAM wparam, LPARAM lparam)
{
    UINT vk = (UINT)wparam;
    if (vk == VK_SHIFT)   vk = MapVirtualKey((lparam >> 16) & 0xff, MAPVK_VSC_TO_VK_EX);
    if (vk == VK_CONTROL) vk = (lparam & (1 << 24)) ? VK_RCONTROL : VK_LCONTROL;
    if (vk == VK_MENU)    vk = (lparam & (1 << 24)) ? VK_RMENU : VK_LMENU;
    if (vk == VK_RETURN && (lparam & (1 << 24))) vk = VK_RETURN;
    if (vk == VK_LCONTROL || vk == VK_RCONTROL) vk = VK_CONTROL;
    if (vk == VK_LSHIFT   || vk == VK_RSHIFT)   vk = VK_SHIFT;
    if (vk == VK_LMENU    || vk == VK_RMENU)    vk = VK_MENU;
    return doom_key(vk);
}

void doom_post(int type, int d1, int d2, int d3)
{
    event_t e;
    e.type = type; e.data1 = d1; e.data2 = d2; e.data3 = d3;
    D_PostEvent(&e);
}

void win_toggle_fullscreen(void)
{
    DWORD style = GetWindowLong(hwnd, GWL_STYLE);
    if (style & WS_OVERLAPPEDWINDOW) {
        MONITORINFO mi = { sizeof(mi) };
        if (GetWindowPlacement(hwnd, &prevplace) &&
            GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLong(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                mi.rcMonitor.right - mi.rcMonitor.left,
                mi.rcMonitor.bottom - mi.rcMonitor.top,
                SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLong(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &prevplace);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

static void recenter_mouse(void)
{
    if (!win_focused) return;
    RECT rc; POINT c;
    GetClientRect(hwnd, &rc);
    c.x = (rc.right - rc.left) / 2;
    c.y = (rc.bottom - rc.top) / 2;
    ClientToScreen(hwnd, &c);
    SetCursorPos(c.x, c.y);
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
        I_Quit();
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            winw = LOWORD(lp); winh = HIWORD(lp);
            if (winw <= 0) winw = 1;
            if (winh <= 0) winh = 1;
            win_resized = 1;
        }
        return 0;
    case WM_SETFOCUS:
        win_focused = 1; return 0;
    case WM_KILLFOCUS:
        win_focused = 0; mbuttons = 0; return 0;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
        if (wp == VK_RETURN && (GetKeyState(VK_MENU) & 0x8000)) {
            win_toggle_fullscreen();
            return 0;
        }
        if (!(lp & (1 << 30))) doom_post(ev_keydown, xlatekey(wp, lp), 0, 0);
        if (msg == WM_SYSKEYDOWN) return 0;
        break;
    case WM_SYSKEYUP:
    case WM_KEYUP:
        doom_post(ev_keyup, xlatekey(wp, lp), 0, 0);
        if (msg == WM_SYSKEYUP) return 0;
        break;
    case WM_LBUTTONDOWN: mbuttons |= 1; doom_post(ev_mouse, mbuttons, 0, 0); SetCapture(h); return 0;
    case WM_LBUTTONUP:   mbuttons &= ~1; doom_post(ev_mouse, mbuttons, 0, 0); if (!mbuttons) ReleaseCapture(); return 0;
    case WM_RBUTTONDOWN: mbuttons |= 2; doom_post(ev_mouse, mbuttons, 0, 0); SetCapture(h); return 0;
    case WM_RBUTTONUP:   mbuttons &= ~2; doom_post(ev_mouse, mbuttons, 0, 0); if (!mbuttons) ReleaseCapture(); return 0;
    case WM_MBUTTONDOWN: mbuttons |= 4; doom_post(ev_mouse, mbuttons, 0, 0); SetCapture(h); return 0;
    case WM_MBUTTONUP:   mbuttons &= ~4; doom_post(ev_mouse, mbuttons, 0, 0); if (!mbuttons) ReleaseCapture(); return 0;
    case WM_MOUSEMOVE:
        if (win_focused) {
            RECT rc; POINT pt;
            GetClientRect(h, &rc);
            pt.x = (rc.right - rc.left) / 2;
            pt.y = (rc.bottom - rc.top) / 2;
            {
                int dx = (int)(short)LOWORD(lp) - pt.x;
                int dy = (int)(short)HIWORD(lp) - pt.y;
                if (dx || dy) {
                    doom_post(ev_mouse, mbuttons, dx << 2, -dy << 2);
                    ClientToScreen(h, &pt);
                    SetCursorPos(pt.x, pt.y);
                }
            }
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { SetCursor(NULL); return TRUE; }
        break;
    }
    return DefWindowProc(h, msg, wp, lp);
}

int win_open(int width, int height)
{
    WNDCLASSA wc;
    RECT rc = { 0, 0, width, height };
    HINSTANCE inst = GetModuleHandleA(NULL);

    winw = width; winh = height;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = "DoomWin32";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassA(&wc);
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    hwnd = CreateWindowA("DoomWin32", "DOOM (doom-windows-native, DX12)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, inst, NULL);
    if (!hwnd) return 0;
    GetClientRect(hwnd, &rc);
    winw = rc.right - rc.left;
    winh = rc.bottom - rc.top;
    if (winw <= 0) winw = width;
    if (winh <= 0) winh = height;
    return 1;
}

void win_surface(void **hwnd_out) { *hwnd_out = hwnd; }
void win_size(int *w, int *h) { *w = winw; *h = winh; }

void win_pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) I_Quit();
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

void win_close(void)
{
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = NULL;
    }
}
