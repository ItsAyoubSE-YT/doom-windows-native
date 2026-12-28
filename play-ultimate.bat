@echo off
setlocal
set "DOOMWADDIR=%~dp0wad\games\ultimate"
start "" "%~dp0doom-windows-native.exe" %*
