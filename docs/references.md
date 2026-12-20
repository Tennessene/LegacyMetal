# Source review

Read-only references. No implementation source or binaries incorporated. Project distribution license remains open.

| Pinned source | License | Files and purpose |
| --- | --- | --- |
| [mtld3d 28cd9e9](https://github.com/notmgn/mtld3d/tree/28cd9e94a777b7edcc0024c9777103a2a0f6ba20) | zlib | INSTALL.md, Makefile, windows/shim, unix/unix/src/metal/macdrv.rs and windows/core/src/dxso.rs for packaging, bridge and compiler boundaries |
| [DXMT f9bff57](https://github.com/3Shain/dxmt/tree/f9bff574266e135291e00099de2268738b1f72ce) | LGPL 2.1 or later | docs/DEVELOPMENT.md and src/winemetal for ABI and client view lifetime |
| [Mullion 4a1038d](https://github.com/dttdrv/mullion/tree/4a1038d89a1cfbd5277b3aaa80a569d88f96be7b) | LGPL 2.1 license file | install.sh and src/winemetal for packaging and WoW64 dispatch |
| [Schnitzel fda72d5](https://github.com/Tennessene/Schnitzel/tree/fda72d5618314bcc2185052aa14d016f0c84c58b) | GPL v3 license file | Sources/SchnitzelKit/Graphics/RegistryPlan.swift and Wine/WineRuntime.swift for launcher behavior |
| [Wine 11.0](https://github.com/wine-mirror/wine/tree/wine-11.0) | LGPL 2.1 or later | include/winternl.h, include/wine/unixlib.h and dlls/winecrt0/unix_lib.c for call conventions and query class |

Recheck individual file notices before any reuse. The diagnostic DLL uses its own small loader and fixed-width protocol.
