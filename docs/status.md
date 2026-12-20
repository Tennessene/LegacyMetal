# Session 6

The [previous partial Blt failure](logs/primary/before.log) is resolved. See [windowed primary results](compatibility.md#windowed-primary-updates) and [bridge v3](architecture.md#partial-primary-updates). Rebuild the DLL and host together. No existing game installations changed.

- Passed `make test hosts test-ddraw`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Current gap — explicit 8-bit indexed surfaces and palette creation remain unsupported. Next, probe an odd-width indexed surface on the builtin x86 runner. Check pitch and indices, attach a 256-entry palette, present it, change two entries without rewriting any pixels, then compare the resulting colors and unchanged indices.
- Primary reads require an explicit client-contained rectangle and DDLOCK_READONLY. Writable primary locks, keyed writes directly to the primary, HWND clip-list queries, display modes, flips and GDI remain open. The resize policy needs Windows comparison.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
