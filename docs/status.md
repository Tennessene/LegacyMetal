# Session 29

The [activation probe](compatibility.md#cross-process-activation) checks the foreground PID, both indexed surfaces, restoration with a locked back buffer and the next flip. An initial three-second helper startup deadline expired before the child showed its window. The probe now pumps Win32 messages and waits up to 30 seconds for that PID, stopping early on child exit.

- Passed `make test hosts test-ddraw`, `make crossover-offscreen`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`. The two activation probes verified 79 private Metal targets each.
- Two visible `make crossover` runs passed the builtin control and Metal clear, then failed the first x86 Stage 0 drawable timestamp. The macOS display reported awake and unlocked. WindowServer did not report the probe window on screen during diagnostic sampling. The cause remains unresolved. x64 Stage 0, both visible DirectDraw probes and visible asynchronous submission remain untested in this run. Next, retry with the test windows visible on the current desktop.
- The last full visible pass was [Session 28](compatibility.md#fullscreen-flips). No changes to the bridge or renderer this session.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized, minimized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
