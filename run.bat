@echo off
rem Windows port: Copyright (C) 2026 Ayoub Assouar
rem SPDX-License-Identifier: GPL-2.0-only
rem Runs doom-windows-native.exe with the WAD from .\wad (or your own DOOMWADDIR).
rem Saves and .doomrc share %APPDATA%\linuxdoom, same as the embedded build.
setlocal
if not defined DOOMWADDIR set "DOOMWADDIR=%~dp0wad"
set "SAVES=%APPDATA%\linuxdoom"
if not exist "%SAVES%" mkdir "%SAVES%"
start "" /D "%SAVES%" "%~dp0doom-windows-native.exe" %*
endlocal
