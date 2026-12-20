# Session 5

The [unsupported offscreen stretch](logs/stretch/before.log) now has regression coverage for scaling, color keys, overlap and explicit clip lists. See [compatibility](compatibility.md#offscreen-stretch-and-clipping) and [implementation details](architecture.md#offscreen-stretch-and-clipping).

- Regression commands are `make hosts test-ddraw crossover`, `tools/audit.sh` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Current gap — primary Blt still requires the entire client and a whole source. Next present a solid background, then update a small primary rectangle from an offset source, partially outside the client. Check preserved pixels, clipping at each edge and resize behavior. Keep the full-client upload fast path.
- Other gaps include HWND clip-list queries, 8-bit palettes, display modes, flips, GDI and other API revisions. CrossOver key discrepancies still need a Windows baseline. Native ARM64 Wine needs its own verified driver adapter.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
