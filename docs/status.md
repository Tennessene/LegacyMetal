# Session 7

The [indexed surface creation failure](logs/palette/before.log) is resolved. See [palette results](compatibility.md#indexed-offscreen-palettes) and the [frame layout](architecture.md#indexed-offscreen-surfaces). Rebuild the DLL and host together. Testing used disposable bottles.

- Passed `make test hosts test-ddraw`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Palette edits apply on the next Blt to the RGB primary. Indexed primary modes, automatic recoloring on SetEntries and mixed-format offscreen copies remain open.
- Next, probe odd-width RGB555 and RGB565 surfaces on the x86 control. Compare returned masks, pitch, subrectangle locks and primary colors before implementing Metal conversion.
- Primary reads require an explicit client-contained rectangle and DDLOCK_READONLY. Writable primary locks, keyed writes directly to the primary, HWND clip-list queries, display modes, flips and GDI remain open. The resize policy needs Windows comparison.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
