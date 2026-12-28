<div align="center">

# Native Windows DOOM

**id Software's 1993 classic, running natively on a modern Windows desktop.**

![Platform](https://img.shields.io/badge/platform-Windows-0078D6?logo=windows&logoColor=white)
![Language](https://img.shields.io/badge/language-C-00599C?logo=c&logoColor=white)
![Video](https://img.shields.io/badge/video-DirectX%2012-0066CC?logo=windows&logoColor=white)
![Build](https://img.shields.io/badge/build-32--bit-555)

</div>

---

## About

A platform layer for id's `linuxdoom-1.10`, ported to Windows. This repo holds
only the port; the engine comes from
[id-Software/DOOM](https://github.com/id-Software/DOOM) and is left untouched
apart from the one-line `r_things.c` bounds fix (applied automatically by
`build.bat`).

| Area  | Backend                          |
|-------|----------------------------------|
| Video | DirectX 12 (DXGI flip model)     |
| Input | Win32 window and raw mouse       |
| Sound | WinMM (`waveOut`), 8 mixed SFX   |
| Music | OPL3 emulation (Nuked-OPL3)      |

## Requirements

- Windows 10/11 and a DirectX 12-capable GPU (falls back to WARP)
- Visual Studio 2022 C++ build tools with the Windows 10/11 SDK
  ("Desktop development with C++")
- Your own DOOM IWAD (`doom.wad`, `doom1.wad`, `doomu.wad`, `doom2.wad`, `tnt.wad`, `plutonia.wad`, or `doom2f.wad` — no game data is included)

## Build

From the parent of this repo:

```bat
git clone https://github.com/id-Software/DOOM.git
cd DOOM
git clone https://github.com/ItsAyoubSE-YT/doom-windows-native.git native
cd native
build.bat
```

`build.bat` locates the engine in `..\linuxdoom-1.10` or
`..\DOOM\linuxdoom-1.10` (or set `DOOM_SRC`), finds the Visual Studio build
tools via `vswhere`, applies the engine fix, compiles everything with MSVC and
links `doom-windows-native.exe`.

```bat
build.bat x64
```

builds a 64-bit executable instead; the default is 32-bit to match the engine.

## Supported games

The engine auto-detects the game from the IWAD filename, so it runs the whole
classic Doom family — not just DOOM 1:

| IWAD file       | Game                          | Maps           |
|-----------------|-------------------------------|----------------|
| `doom1.wad`     | DOOM Shareware                | E1M1–E1M9      |
| `doom.wad`      | DOOM Registered               | E1M1–E3M9      |
| `doomu.wad`     | The Ultimate DOOM (retail)    | E1M1–E4M9      |
| `doom2.wad`     | DOOM II: Hell on Earth        | MAP01–MAP32    |
| `tnt.wad`       | Final DOOM: TNT: Evilution    | MAP01–MAP32    |
| `plutonia.wad`  | Final DOOM: The Plutonia Exp. | MAP01–MAP32    |
| `doom2f.wad`    | DOOM II (French)              | MAP01–MAP32    |

IWADs are searched in this order: `doom2f.wad`, `doom2.wad`, `plutonia.wad`,
`tnt.wad`, `doomu.wad`, `doom.wad`, `doom1.wad` (first one found wins).
Custom WADs can be loaded with `-file`.

## Run

Put an IWAD from the table above in `wad\`, then:

```bat
run.bat
```

Name the Ultimate DOOM IWAD `doomu.wad` (not `doom.wad`) so the engine enables
Episode 4.

To keep several games installed, put each IWAD in its own folder
(`wad\games\doom2\doom2.wad`, `wad\games\ultimate\doomu.wad`,
`wad\games\tnt\tnt.wad`, `wad\games\plutonia\plutonia.wad`) and use the
launchers:

| Launcher             | Game                              |
|----------------------|-----------------------------------|
| `play-doom2.bat`     | DOOM II: Hell on Earth            |
| `play-ultimate.bat`  | The Ultimate DOOM (E1–E4)         |
| `play-tnt.bat`       | Final DOOM: TNT: Evilution        |
| `play-plutonia.bat`  | Final DOOM: The Plutonia Exp.     |
| `play-shareware.bat` | DOOM Shareware (`wad\doom1.wad`)  |

Extra arguments are passed through: `play-doom2.bat -warp 15`,
`play-ultimate.bat -warp 4 1`, `play-doom2.bat -fullscreen`.

| Option          | Effect                     |
|-----------------|----------------------------|
| `-fullscreen`   | Start in fullscreen        |
| `Alt` + `Enter` | Toggle fullscreen          |

The executables are native Windows GUI binaries (no console window). If
startup fails (for example the WAD is missing), the error is shown in a
message box; stderr redirection still works when launched from a terminal.

Set `DOOMWADDIR` to load the WAD from another folder. Saves and `.doomrc` go to
`%APPDATA%\linuxdoom`.

> [!NOTE]
> `build.bat` also builds `doom-windows-native-embedded.exe` with `wad\doom.wad` embedded as a
> resource when that file exists. Don't share the result unless the WAD's
> license allows it.

## Credits and licenses

- **Windows port:** Copyright (C) 2026 Ayoub Assouar, GPL v2
- **Engine:** id Software, GPL (see [`LICENSE`](LICENSE))
- **OPL3 emulator:** Nuked-OPL3, commit `267ec68`, LGPL (see [`LICENSE.Nuked-OPL3`](LICENSE.Nuked-OPL3))
