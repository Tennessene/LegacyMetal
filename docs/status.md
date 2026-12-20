# Session 11

The [GDI probes](compatibility.md#offscreen-gdi-access) passed in disposable CrossOver bottles.

- Passed `make test hosts test-ddraw`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Palette edits apply on the next Blt to the RGB primary. Indexed primary modes, automatic recoloring on SetEntries and mixed-format offscreen copies remain open.
- Primary locks require a client-contained rectangle. Write-only callers must overwrite the whole lock. Whole-screen locks, keyed primary writes, HWND clip-list queries, display modes and flips remain open.
- GetDC and ReleaseDC work only on XRGB32 offscreen surfaces. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers. Next, implement source color keys on windowed primary blits.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
