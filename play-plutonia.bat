@echo off
setlocal
set "DOOMWADDIR=%~dp0wad\games\plutonia"
start "" "%~dp0doom-windows-native.exe" %*
