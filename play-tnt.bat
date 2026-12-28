@echo off
setlocal
set "DOOMWADDIR=%~dp0wad\games\tnt"
start "" "%~dp0doom-windows-native.exe" %*
