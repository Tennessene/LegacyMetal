# Session 18

The [upload reuse probes](compatibility.md#full-client-upload-reuse) skipped 28 of 30 copies while verifying every draw. Rebuild all bridge components. Visible v5 presentation is unverified.

- Passed `make test hosts test-ddraw`, `make crossover-offscreen`, `tools/audit.sh` and `make progress check-progress`. The visible `make crossover` run passed the control and x86 Stage 0, then lost the x64 presentation timestamp when macOS locked the screen. Remaining visible checks are untested. Rerun with the display awake. The dashboard excludes tasks gated by those checks until they pass again.
- Next, verify DirectDraw 1 palette handling across shared surfaces and DC access. Primary flip chains require exclusive mode. No desktop mode changes have been attempted.
- Palette edits apply on the next Blt to the RGB primary. Indexed primary modes, automatic recoloring on SetEntries and mixed-format copies into packed surfaces remain open.
- Primary locks require a client-contained rectangle. Write-only callers must overwrite the whole lock. Whole-screen locks, IsClipListChanged, display mode changes and exclusive flips remain open.
- GetDC and ReleaseDC work only on XRGB32 offscreen surfaces. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
