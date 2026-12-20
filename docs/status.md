# Session 27

[Focus recovery](compatibility.md#focus-recovery) passed on x86 and x64 between two windows of the same probe. Each visible run verified 51 full presentations and 26 updates. The implementation samples activation during DirectDraw calls and can miss a complete focus cycle between calls. Cross-process switching, minimization and physical fullscreen are unverified.

[Visible mode transitions](compatibility.md#visible-mode-transitions) passed on x86 and x64. Reattaching the Metal view on primary replacement previously lost the first new presentation timestamp on an awake display. Retaining the view on the DirectDraw object fixed the test. The host still supports one active window.

[Adapter enumeration and visible retest](compatibility.md#visible-bridge-v5-retest) passed on x86 and x64. The earlier screen lock interrupted the x64 Stage 0 timestamp check. The complete rerun passed with the display awake, including visible clip polling and asynchronous x86 submission. No tests remain withheld.

- The README workflow passed with a deprecated Node 20 checkout warning. The workflow now pins checkout v7.0.1 and runs when the progress tests change.
- Passed `make test hosts test-ddraw`, `make crossover-offscreen`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. The initial adapter probe build hit a Winsock name collision and a missing outer argument. The corrected callback builds on both architectures.
- Only the default adapter is exposed. Secondary devices are unimplemented. Next, investigate fullscreen window placement and cross-process activation.
- The exclusive slot is process-local. The DLL leaves the OS mode and window geometry alone. Fullscreen window management remains open. Release the logical primary before changing modes.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
