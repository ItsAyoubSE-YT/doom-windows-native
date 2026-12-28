@echo off
setlocal
set "DOOMWADDIR=%~dp0wad"
start "" "%~dp0doom-windows-native.exe" %*
