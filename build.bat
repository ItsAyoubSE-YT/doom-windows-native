@echo off
rem Windows port: Copyright (C) 2026 Ayoub Assouar
rem SPDX-License-Identifier: GPL-2.0-only
rem Usage: build.bat [x86|x64]     (default: x86, matching id's 32-bit engine)
setlocal enabledelayedexpansion

set "ARCH=x86"
set "VCBAT=vcvars32.bat"
if /i "%~1"=="x64" ( set "ARCH=x64" & set "VCBAT=vcvars64.bat" )

rem --- locate the id Software DOOM engine (linuxdoom-1.10) ---
if defined DOOM_SRC (
  set "SRC=%DOOM_SRC%"
) else (
  set "SRC=..\linuxdoom-1.10"
  if not exist "!SRC!\doomdef.h" (
    if exist "..\DOOM\linuxdoom-1.10\doomdef.h" set "SRC=..\DOOM\linuxdoom-1.10"
  )
)
if not exist "%SRC%\doomdef.h" (
  echo error: linuxdoom-1.10 not found.
  echo Clone https://github.com/id-Software/DOOM and put this repo in DOOM\native,
  echo or set DOOM_SRC to the path of linuxdoom-1.10.
  exit /b 1
)

rem --- locate Visual Studio C++ build tools ---
set "PF86=%ProgramFiles(x86)%"
set "VCVARS="
for /f "usebackq tokens=*" %%i in (`"%PF86%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath 2^>nul`) do (
  if exist "%%i\VC\Auxiliary\Build\%VCBAT%" set "VCVARS=%%i\VC\Auxiliary\Build\%VCBAT%"
)
if not defined VCVARS (
  if exist "%PF86%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\%VCBAT%" (
    set "VCVARS=%PF86%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\%VCBAT%"
  )
)
if not defined VCVARS (
  echo error: Visual Studio C++ build tools not found.
  echo Install "Desktop development with C++" from the Visual Studio Installer.
  exit /b 1
)
call "%VCVARS%" >nul

rem --- apply the one-line engine fix the Linux port also needs ---
call "%~dp0patch_engine.bat" "%SRC%" || exit /b 1

if not exist obj mkdir obj

echo [1/3] compiling id's linuxdoom-1.10 engine...
for %%f in ("%SRC%\*.c") do (
  set "N=%%~nxf"
  if /i not "!N!"=="i_video.c" if /i not "!N!"=="i_sound.c" if /i not "!N!"=="i_main.c" (
    cl /nologo /c /O2 /W0 /TC /DNORMALUNIX /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE ^
       /FIwin_compat.h /I. /Icompat /I"%SRC%" /Foobj\ "%%f" || exit /b 1
  )
)

echo [2/3] compiling Windows platform layer...
for %%f in (win_compat.c i_win32.c i_video_dx12.c i_sound_winmm.c i_main_win.c opl3.c) do (
  cl /nologo /c /O2 /W3 /TC /std:c11 /DNORMALUNIX /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE ^
     /FIwin_compat.h /I. /Icompat /I"%SRC%" /Foobj\ "%%f" || exit /b 1
)

rem /SUBSYSTEM:WINDOWS makes it a native GUI exe with no console window;
rem /ENTRY:mainCRTStartup keeps the regular main() in i_main_win.c.
echo [3/3] linking doom-windows-native.exe...
if exist obj\embed_win.obj del obj\embed_win.obj
link /nologo /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OUT:doom-windows-native.exe obj\*.obj d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib ws2_32.lib user32.lib gdi32.lib winmm.lib || exit /b 1
echo built doom-windows-native.exe

rem --- all-in-one build (WAD embedded as a resource) ---
if exist "wad\doom.wad" (
  echo building doom-windows-native-embedded.exe...
  rc /nologo /fo obj\doom.res doom.rc || exit /b 1
  cl /nologo /c /O2 /W3 /TC /std:c11 /DNORMALUNIX /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /DEMBED_WAD ^
     /FIwin_compat.h /I. /Icompat /I"%SRC%" /Foobj\embed_win.obj embed_win.c || exit /b 1
  cl /nologo /c /O2 /W3 /TC /std:c11 /DNORMALUNIX /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /DEMBED_WAD ^
     /FIwin_compat.h /I. /Icompat /I"%SRC%" /Foobj\i_main_win.obj i_main_win.c || exit /b 1
  link /nologo /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OUT:doom-windows-native-embedded.exe obj\*.obj obj\doom.res d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib ws2_32.lib user32.lib gdi32.lib winmm.lib || exit /b 1
  echo built doom-windows-native-embedded.exe
) else (
  echo wad\doom.wad not found - skipped doom-windows-native-embedded.exe ^(embedded WAD^)
)

echo done.
endlocal
