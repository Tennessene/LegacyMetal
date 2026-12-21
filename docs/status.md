# Session 31

[Minimize and restore](compatibility.md#minimized-exclusive-windows) passed with settled Win32 transitions on CrossOver x86 and x64. The Metal view detaches during minimization. The renderer retains its queue and indexed pixels. A primary created while minimized waits for the first application draw after restoration.

- Passed `make test hosts test-ddraw`, `make crossover`, `make crossover-offscreen`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- Retaining the old view timed out. Detaching only after reopening also missed a timestamp. The visible probes now exercise both minimize cases and check 55 full presentations and 26 updates per guest. Only the test harness waits for system animations.
- An immediate color fill following deferred fullscreen placement can still lose its first presentation timestamp. Loss and restore remains partial. Next, test an immediate first draw against a signal that the resized view is ready.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
