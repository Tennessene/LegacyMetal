# Session 30

[Visible presentation retest](compatibility.md#visible-presentation-retest) passed twice in separate bottles on CrossOver x86 and x64. Both paths verified the Stage 0 pattern and DirectDraw fullscreen flips, cross-process activation and restoration. The asynchronous x86 probe completed 140 submissions and drained.

- Early attempts missed the first timestamp on x86 DirectDraw, x64 DirectDraw and x86 Stage 0. A size flush alone still produced a nonpositive timestamp on repeat. The host now also flushes the main thread’s pending view attachment before requesting the first drawable. No timing thresholds or pixel checks changed. The intermittent failure’s cause remains unproven.
- Passed `make test hosts test-ddraw`, `make crossover`, `tools/audit.sh` and `make progress check-progress`. The independent offscreen and activation results are from Session 29. Next, test restoring a minimized exclusive window.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized, minimized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
