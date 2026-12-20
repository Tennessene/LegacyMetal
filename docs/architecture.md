# First frame

The Windows control uses DirectDrawCreate from Wine. The separate Metal mode loads legacymetal.dll and never calls DirectDraw. Its exported stdcall function obtains the Unix function table with NtQueryVirtualMemory class 1000 and calls the ntdll dispatcher. A Wine builtin signature at DOS stub offset 64 and architecture-specific placeholder files allow discovery through the temporary bottle's DllPath. This is a private Wine ABI. The MinGW stub layout and CrossOver version are assumptions to recheck on upgrades.

The x86_64 Mach-O library exposes both Wine tables. One synchronous request includes a version, byte count, operation, 32-bit window ID, dimensions, nonce, reply and inline opaque BGRA pixels. The two layouts have identical size and contain no embedded pointers. The native check rejects a bad version and checks all 64 clear pixels. The PE caller checks the complemented nonce.

The host resolves the private macdrv_functions table from the loaded driver, acquires the HWND's client view, attaches a Metal view, releases the window data and later detaches before DestroyWindow. macdrv handles view creation. The probe issues all requests on one Windows UI thread and owns a single view. The host expands the pattern on CPU, blits through Metal to a readable CAMetalLayer drawable and copies it back in the same command buffer. It waits for completion and a positive presentation timestamp, then compares every texel against independent band boundaries. This verifies the drawable before composition. Occlusion, Retina backing scale, main-thread behavior across drivers and final on-screen compositing still need checks. Per-frame blocking and full readback are diagnostic only.

## Reuse decision

See [pinned sources](references.md).

- mtld3d separates a native or builtin D3D9 PE from a builtin shim and Rust Unix library. The same dispatch table serves WoW64. It uses macdrv client views and supports bottle-local placeholders. Adopt the deployment approach. Its pure Rust DXSO parser and MSL emitters merit separate shader fixture tests in stage 2. Leave the D3D9-specific state and host out of this core. A source baseline lacked winebuild and rustup. No third-party runtime was installed.
- DXMT pairs Windows winemetal thunks with a 64-bit Unix library for both PE architectures. It exposes separate WoW64 entries and resolves macdrv through a table or individual symbols. Its runner layout and D3D10/11 resources stay independent.
- Mullion extends that design with generated 32-bit thunks and additional architectures. Its installer stages runner libraries and prefix DLLs. Avoid replacing shared components or taking on its D3D10–12 shader stack.
- The project depends on none of these renderers. Only CrossOver's table layout was exercised. Before trying another driver, confirm its exported table and view ownership. Do not assume compatibility from a matching symbol alone.
