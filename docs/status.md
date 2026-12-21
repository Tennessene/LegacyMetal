# Session 33

[DirectDraw 2 device](compatibility.md#directdraw-2-device) passed discovery, identity, a video memory query and a cross-version blit on the builtin x86 control and LegacyMetal x86 and x64. The project also passed logical mode and refresh validation through version 2 with version 1 readback.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover`, `make crossover-offscreen`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`. No new test failures.
- DirectDraw 2 remains partial. Video memory is reported as zero, system-memory queries and VGA flags are unsupported, and both device versions still lack methods including DuplicateSurface and EnumSurfaces. Next, test DuplicateSurface on an x86 system-memory surface, including shared writes and release order.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
