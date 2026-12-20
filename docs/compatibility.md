# Compatibility

Probe v1 on macOS 27.2.1, Apple M5. CrossOver 26.3.0.39832 with a fresh win10_64 bottle.

| Test | Selection | Observed result | Evidence |
| --- | --- | --- | --- |
| x86 DirectDraw 1 control | ddraw=b | Builtin DLL, 32-bit RGB, pitch 640. Lock, Unlock, clipper and 30 Blt calls succeeded. Backend and displayed colors unverified. | [Control](logs/control.log) |
| x86 WoW64 bridge | Temporary DllPath, no graphics override | Metal on x86_64, 30 presentations and exact drawable reads, clean close | [x86](logs/metal32.log) |
| x64 bridge | Same | Metal on x86_64, 30 presentations and exact drawable reads, clean close | [x64](logs/metal64.log) |
| Native arm64 | No runner | Metal clear passed | [Native](logs/native.log) |
| Stock Wine | Unavailable | Untested | — |
| Schnitzel | No app launch | Untested | [Notes](schnitzel.md) |

For each Metal window the client moved from (104,150) to (234,210). Ten frames measured 492×356 and twenty measured 652×476. No tolerance was used. [Direct imports](logs/imports.log) exclude other graphics APIs from the project dependencies. A loaded-module trace, Metal capture and visual comparison after composition remain open. No games or project DirectDraw entry points tested.
