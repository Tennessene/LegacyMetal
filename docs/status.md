# Session 36

[Bounded source uploads](compatibility.md#bounded-source-uploads) passed on CrossOver x86 and x64. A one-pixel source edit before a full-client draw now copies 4 bytes instead of the whole source. Both guests verified 70 full presentations and 26 partial updates.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover-offscreen`, `make crossover`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`. Windows binaries were built with MinGW GCC 16.2.0.
- The regression first ran against the previous runtime and copied 512 bytes for every edit. Pixels were already correct.
- GDI writes, flip chains and edits after a partial client draw still upload the full source. One bounding box covers all edits, so distant edits also upload what lies between them.
- Frame time is unmeasured. A game that writes outside its locked rectangle could show stale pixels. Check this in the first game test.
- Next, let each of the three upload slots keep its own version, so a flip chain can update the older buffer instead of uploading it in full. Start with a native two-source test that alternates one-pixel edits.
- DirectDraw 2 reports zero video memory. System-memory queries and VGA flags remain unsupported.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host together for bridge v6. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
