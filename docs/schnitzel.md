# Schnitzel status

Tested on December 21, 2026 with Schnitzel source d8c818e and engine schnitzel-engine-26.3.0-11 on macOS 27.2.1 and Apple M5. All runs used new prefixes under /private/tmp. The installed engine was only read or cloned. No existing Pfanne was opened.

## What works

| Check | Result |
| --- | --- |
| Probe suite on the engine, game-local DLL | Hidden and visible passed on [x86](logs/schnitzel/ddraw-i386.log) and [x64](logs/schnitzel/ddraw-x86_64.log), Stage 0 on [x86](logs/schnitzel/metal32.log) and [x64](logs/schnitzel/metal64.log) |
| Probes started by Schnitzel's launcher, component folder | 100 hidden pictures each, then 79 visible and 26 partial updates each on [x86](logs/schnitzel/launcher-visible-32.log) and [x64](logs/schnitzel/launcher-visible-64.log) |
| StarCraft demo started by Schnitzel's launcher | Menu to tutorial map, correct pointer, [clean exit with status 0](logs/schnitzel/starcraft-launcher.log) |

The launcher was schnitzel-cli, built from a copy of the source. It uses the same code as the app's Run. Its data folder was moved with SCHNITZEL_DATA_DIR. The Pfanne used the WineD3D layer. The app itself, DXMT and games started by a store launcher are untested.

## Component folder

`make component` writes build/component. Wine loads it as a set of builtin DLLs when it searches that folder first. No DLL override is needed. Nothing goes into the game or the prefix except the placeholders of Glide. Removing the setting removes LegacyMetal for DirectX.

    i386-windows/ddraw.dll
    x86_64-windows/ddraw.dll
    x86_64-unix/ddraw.so
    the same three for d3d9 and d3d8
    i386-windows and x86_64-unix alone for glide, glide2x and glide3x, which are 32-bit
    placeholders/glide.dll, glide2x.dll and glide3x.dll

`make schnitzel-component-offscreen ENGINE=/path/to/engine` runs every hidden probe from this folder. [All pass](logs/component/schnitzel.log).

### Glide needs a placeholder

Wine looks into the folder only for names that it finds in the prefix or beside the game. New prefixes have files for ddraw, d3d8 and d3d9, but none for Glide. A program then gets no Glide at all, which the check above confirms.

- Copy the files of `placeholders` into `drive_c/windows/syswow64` of the Pfanne, unless files with these names are there. They carry Wine's mark for placeholders, so they never run themselves. To remove LegacyMetal, delete them again.
- A game that brings its own glide2x.dll needs none. LegacyMetal takes its place, because Wine searches the folder first. This was checked with glide.dll.
- Schnitzel does this by itself on its branch legacymetal since commit 3336e9a. That branch is not in its main yet. It adds the files while a program in the Pfanne uses LegacyMetal and removes them when none does. All three probes [passed there](logs/component/schnitzel-pfanne.log), hidden, in a throwaway WineD3D Pfanne, and the Unreal Tournament demo of 1999 plays there through Glide. The owner did the same from the app in a D3DMetal Pfanne. Games started by Steam were not tried.

Schnitzel's Wine patch 0002 already gives listed programs another builtin folder. This is how the test ran.

    schnitzel-cli run --env SCHNITZEL_WINE_GRAPHICS_DLLPATH=/path/to/component \
        --env SCHNITZEL_WINE_GRAPHICS_PROGRAMS=starcraft.exe PFANNE /path/to/Starcraft.exe

## What the app needs

The Schnitzel project reported a first version of the first two items on its branch legacymetal, commit a708b62. LegacyMetal then ran StarCraft through that option in a WineD3D and a D3DMetal Pfanne with engine 26.3.0-11. The picture, pointer and exit were correct in both, without any manual variables. A game started by Steam is untested.

- A per-game LegacyMetal choice, like usesDXVK. It should use its own pair of variables with the same matching. Schnitzel already uses the pair above for programs that need Wine's own graphics, and one process cannot have both folders.
- A LegacyMetal component type with a pinned version.
- A license for LegacyMetal. None is chosen yet.

## Using the reported integration

Use a schnitzel-cli built from that branch and a separate SCHNITZEL_DATA_DIR. Import again after every `make component`, because each build becomes its own version.

    schnitzel-cli import-legacymetal /path/to/LegacyMetal
    schnitzel-cli set PFANNE legacymetal VERSION
    schnitzel-cli set PFANNE program Starcraft.exe legacyMetal
    schnitzel-cli run PFANNE /path/to/Starcraft.exe

The import requires matching DLL and Unix library names and the builtin mark in each DLL. `make component` meets that. Engines through 26.3.0-11 reuse the variables above. Engine 26.3.0-12 gets a separate pair, which a game started by Steam in a D3DMetal Pfanne needs. A game that ships its own DLL should get LegacyMetal all the same. That was checked with glide.dll and ddraw.dll in session 73. An earlier version of this page said the opposite.

## Direct3D 9 beside Auto and DXVK

[Checked hidden](logs/schnitzel/d3d9-choice.log) in throwaway Pfannen with engine 26.3.0-11, for 32 and 64 bits.

| Pfanne | LegacyMetal chosen for a program | Another program | Choice taken back |
| --- | --- | --- | --- |
| Auto, with D3DMetal | LegacyMetal draws | Wine's own | Wine's own |
| WineD3D | LegacyMetal draws | Wine's own | Wine's own |
| DXVK for everything | DXVK draws, the choice has no effect | DXVK | DXVK |

The last one is a fault in Schnitzel. There Wine is told to prefer DXVK's d3d9.dll, and the choice of LegacyMetal does not take that back for the program. A fix was tried in a copy of Schnitzel. With it LegacyMetal draws there too, other programs keep DXVK, and the whole Direct3D 9 probe passes. Schnitzel itself does not have it yet.

## Open points

- New Pfannen use High Resolution Mode. Wine then reports 1470×956 windows to programs that are not DPI aware, while display modes stay 2940×1912. GetDisplayMode returns the larger size there. StarCraft was unaffected. The probes now declare DPI awareness and passed at 2940×1912.
- After a minimize in that mode the probe window reopened one pixel off, before LegacyMetal recorded its place. A plain window did not shift in a separate test. The cause inside Wine is unknown.
- Test a DXMT Pfanne, the app itself and a store launcher.
