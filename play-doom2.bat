@echo off
setlocal
set "DOOMWADDIR=%~dp0wad\games\doom2"
start "" "%~dp0doom-windows-native.exe" %*
