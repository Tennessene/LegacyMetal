# Session 34

[Shared offscreen duplicates and surface enumeration](compatibility.md#shared-offscreen-duplicates-and-surface-enumeration) passed on CrossOver x86 and x64. Both device versions expose DuplicateSurface and EnumSurfaces for existing surfaces.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover`, `make crossover-offscreen`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- The initial builtin x86 control failed the shared-write assertion. Its second run also showed independent pixels. The control now records this divergence. LegacyMetal still requires shared writes in both directions, independent keys and valid storage in both release orders.
- Only XRGB32 duplicates were verified. Primary and flip-chain duplication are rejected. CANBECREATED and several device methods remain unsupported. Next, duplicate a narrow indexed surface, attach different palettes, alternate DC writes and check each conversion to XRGB32.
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
