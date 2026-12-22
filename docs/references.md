# Source review

The sources in this table are read-only references. The only borrowed code is listed in [NOTICES.md](../NOTICES.md). Project distribution license remains open.

| Pinned source | License | Files and purpose |
| --- | --- | --- |
| [mtld3d 28cd9e9](https://github.com/notmgn/mtld3d/tree/28cd9e94a777b7edcc0024c9777103a2a0f6ba20) | zlib | INSTALL.md, Makefile, windows/shim, unix/unix/src/metal/macdrv.rs and windows/core/src/dxso.rs for packaging, bridge and compiler boundaries |
| [DXMT f9bff57](https://github.com/3Shain/dxmt/tree/f9bff574266e135291e00099de2268738b1f72ce) | LGPL 2.1 or later | docs/DEVELOPMENT.md and src/winemetal for ABI and client view lifetime |
| [Mullion 4a1038d](https://github.com/dttdrv/mullion/tree/4a1038d89a1cfbd5277b3aaa80a569d88f96be7b) | LGPL 2.1 license file | install.sh and src/winemetal for packaging and WoW64 dispatch |
| [Schnitzel fda72d5](https://github.com/Tennessene/Schnitzel/tree/fda72d5618314bcc2185052aa14d016f0c84c58b) | GPL v3 license file | Sources/SchnitzelKit/Graphics/RegistryPlan.swift and Wine/WineRuntime.swift for launcher behavior |
| [Wine 11.0](https://github.com/wine-mirror/wine/tree/wine-11.0) | LGPL 2.1 or later | include/winternl.h, include/wine/unixlib.h and dlls/winecrt0/unix_lib.c for call conventions and query class |

Recheck individual file notices before any reuse. The diagnostic DLL uses its own small loader and fixed-width protocol.

## Similar projects

Searched on December 21, 2026. The descriptions come from each project's own page. None was installed or tested. The shader translator of mtld3d was ported on December 22, 2026, from commit c25b6c50.

| Project | License | Covers | Notes |
| --- | --- | --- | --- |
| [mtld3d](https://github.com/athei/mtld3d) | zlib | Direct3D 9, and 8 for 32-bit games | Release 0.19.1 on December 16, 2026. Needs an ARM64 Wine and macOS 26.4. It states that x86_64 Wine cannot load it. |
| [dx9mt](https://github.com/theodorechapman/dx9mt) | None found | Direct3D 9, 32-bit | Experimental, aimed at one game |
| [d9mt, jdrly fork](https://github.com/jdrly/d9mt) | zlib, LGPL 2.1 for its bridge | Direct3D 9, 32 and 64-bit | Found on December 22. Runs on CrossOver 26.3 with Metal 4 and macOS 26. Based on DXVK's front end. Three games by its own account |
| [d9mt](https://github.com/neo773/d9mt) and [d9mt-v2](https://github.com/neo773/d9mt-v2) | None found | Direct3D 9 | The originals that the fork continues |
| [dxmt9](https://github.com/dfdgsdfg/dxmt9) | LGPL 2.1 | Direct3D 9 | Repository created December 20, 2026 |
| [d7vk in DXVK-MacOS](https://github.com/metalsharp/DXVK-MacOS) | Not checked | Direct3D 3 to 7 | Goes through Vulkan and MoltenVK |

No project was found that takes DirectDraw or Glide from Wine directly to Metal. Early Direct3D was found only through Vulkan. The search was short, so others may exist.

## Test program candidates

- [Chicken Tournament](https://github.com/shlusiak/Chicken-Tournament) by Sascha Hlusiak, 2003, GPL-2.0 source for the DirectX 7 SDK. The [author's page](https://www.saschahlusiak.de/chicken-tournament/) offers a 1.6 MB Windows build. It is a 3D game, so it fits Stage 4. Not downloaded.
