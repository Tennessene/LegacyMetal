# Session 9

The [BGR24 probes](compatibility.md#bgr24-offscreen-surfaces) cover three-byte pixels with padded rows and windowed Metal output. Testing used disposable bottles.

- Passed `make test hosts test-ddraw`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Palette edits apply on the next Blt to the RGB primary. Indexed primary modes, automatic recoloring on SetEntries and mixed-format offscreen copies remain open.
- The x86 control returned a 40-byte pitch for 17 pixels. Replicating channel bits produced off-by-one errors. Rounding normalized channels resolved them. Packed display modes and conversions between offscreen formats remain open.
- The initial BGR24 pitch estimate of 60 bytes failed. Matching the observed 56 bytes required byte-based row stepping for stretch and overlap. Next, implement write-only and read-modify-write primary client locks.
- Primary reads require an explicit client-contained rectangle and DDLOCK_READONLY. Writable primary locks, keyed writes directly to the primary, HWND clip-list queries, display modes, flips and GDI remain open. The resize policy needs Windows comparison.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
