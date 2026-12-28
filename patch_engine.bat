@echo off
rem Windows port: Copyright (C) 2026 Ayoub Assouar
rem SPDX-License-Identifier: GPL-2.0-only
rem Applies the same r_things.c bounds fix the Linux port requires.
setlocal
set "SRC=%~1"
if not defined SRC set "SRC=..\linuxdoom-1.10"
powershell -NoProfile -Command "$f = Join-Path $env:SRC 'r_things.c'; $t = [IO.File]::ReadAllText($f); $old = 'while (*check != NULL)'; $new = 'while (check < namelist+NUMSPRITES && *check != NULL)'; if ($t.Contains($old)) { [IO.File]::WriteAllText($f, $t.Replace($old, $new)); Write-Host 'patched r_things.c' } else { Write-Host 'r_things.c already patched' }"
if errorlevel 1 exit /b 1
endlocal
