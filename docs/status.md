# Session 35

[Indexed duplicates and primary readback](compatibility.md#indexed-duplicates-and-primary-readback) passed on CrossOver x86 and x64. Both guests verified 58 full presentations and 26 partial updates. GDI writes through duplicates now have coverage for all five offscreen formats.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover-offscreen`, `make crossover`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- The native regression initially failed with exit 32 because primary readback discarded a reusable upload. The host now preserves that upload and resizes from the saved client texture. The first visible and hidden x86 runs failed an exact GDI index check when two palette entries matched. Distinct test colors resolved the ambiguity.
- Unchanged indices can survive primary reads and alternate palettes. Writes still invalidate the entire upload. Next, instrument a one-pixel offscreen write after a full draw and verify a bounded update against exact full-client pixels, including the same write through a duplicate.
- The builtin x86 control showed independent pixels for DuplicateSurface in session 34. LegacyMetal requires shared pixels. Primary and flip-chain duplication and CANBECREATED enumeration remain unsupported.
- DirectDraw 2 reports zero video memory. System-memory queries and VGA flags remain unsupported.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
