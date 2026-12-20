# Session 28

[Fullscreen flips](compatibility.md#fullscreen-flips) passed on CrossOver x86 and x64. Each guest verified 52 full presentations and 26 updates, including 11 monitor-sized frames. RestoreDisplayMode, normal cooperation and final release restored the initial window styles and bounds.

- Passed `make test hosts test-ddraw`, `make crossover-offscreen`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. No failing checks. Stage 0 passed both visible paths.
- The exclusive slot is process-local. The DLL uses borderless Win32 placement at desktop resolution. Hidden windows defer placement. Initially maximized, minimized and child windows are unsupported for fullscreen. Multiple monitors, cross-process focus changes and physical mode switching remain unverified. Next, exercise focus loss with a second process.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
