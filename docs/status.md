# Session 32

[Immediate redraw after Restore](compatibility.md#immediate-redraw-after-restore) passed in two fresh CrossOver bottles on x86 and x64. The test no longer waits or processes messages after DirectDraw applies its deferred fullscreen placement. It still pumps messages during the earlier system minimize and reopen animations.

- Passed `make test hosts test-ddraw`, `make crossover` twice, `make crossover-offscreen`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- The x64 first fill missed its timestamp despite a matching 1470×956 layer size. Waiting for a single callback also failed. Two focused runs stopped on foreground or minimize preconditions. The final implementation waits through a complete refresh interval only on reattachment. Both full runs passed with the original pixel and timestamp checks.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested. Next, verify DirectDraw 2 discovery through QueryInterface and shared COM identity.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
