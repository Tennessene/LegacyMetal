# Session 4

The [missing GetColorKey failure](logs/keys/before.log) is resolved for XRGB32 offscreen blits. CrossOver x86 and x64 passed the [sprite tests](compatibility.md#color-keys-and-transparent-sprites). The builtin destination-key discrepancy and missing-key BltFast behavior need native Windows comparisons.

- Passing commands were `make hosts test-ddraw crossover` and `make progress check-progress`. Run `make dashboard` for the [local dashboard](http://127.0.0.1:8765/).
- Current gap — offscreen Blt still rejects differently sized rectangles. Next compare a 3×2 multicolor source stretched into a 7×5 destination with a one-pixel border. Check the sampling rule, unchanged border, keyed pixels and an overlapping self-stretch on the builtin control before implementing it.
- Other gaps include primary clipping, 8-bit palettes, display modes, flip chains, GDI, other SDK revisions and additional runners. Native ARM64 Wine needs a verified window adapter.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
