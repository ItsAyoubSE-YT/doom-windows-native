# Security Policy

## Supported versions

Only the latest commit on `main` receives fixes.

## Reporting a vulnerability

Please don't post exploit details in a public place.

1. Use **Security → Report a vulnerability** on this repository, if it's shown.
2. Otherwise, contact [@ItsAyoubSE-YT](https://github.com/ItsAyoubSE-YT) and ask
   for a private way to send the details.

Include the commit you tested, your Windows version, steps to reproduce and the
impact you observed.

This is a personal project, so fixes are made on a best-effort basis.

## Scope and known limits

The engine is 1990s C code (`linuxdoom-1.10`) that was not written to handle
hostile input. The Windows platform layer (Win32, DirectX 12, WinMM, compat
shims) is part of this repository and in scope as well.

- Only load IWADs/PWADs, demos and save games that you trust. WAD loading and
  the embedded-WAD unpacker parse files directly.
- Network games use UDP and have no authentication or encryption. Only play
  with people you trust, on a network you trust.
- Saves and `.doomrc` are written to `%APPDATA%\linuxdoom`; `DOOMWADDIR` picks
  where WADs are loaded from.
- The game does not need administrator rights; run it as a normal user.

Problems in id Software's original engine code can be reported here too.
