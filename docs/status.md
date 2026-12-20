# Session 24

[Clip change polling](compatibility.md#clip-change-polling) passed on both guest widths for explicit and hidden window regions. Visible movement, resize and hiding remain untested with the new polling checks.

The [palette-only tests](compatibility.md#palette-only-upload-cost) verified indexed upload reuse and delayed reads. Visible version 5 presentation is unverified.

- Passed `make test hosts test-ddraw`, `make crossover-offscreen`, `tools/audit.sh` and `make progress check-progress`. The visible `make crossover` run passed the control and x86 Stage 0, then lost the x64 presentation timestamp when macOS locked the screen. Remaining visible checks are untested. Rerun with the display awake. The dashboard excludes tasks gated by those checks until they pass again.
- The dashboard and README identify nine tasks withheld by the last interrupted display run. The offscreen suite directly checks the 17 earlier non-presentation tasks now tied to it. Next, test focus loss and restoration of logical surfaces.
- The exclusive slot is process-local. The DLL leaves the OS mode and window geometry alone. Fullscreen window management, loss on focus changes and restoration remain open. Release the logical primary before changing modes.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host for bridge v5. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft is the next DirectDraw candidate once indexed palettes, display modes and flips are supported. No game run is requested yet. Confirm the edition, patch, imports and any bundled wrapper before choosing a replay. Use the same starting camera, scroll path, menu transitions and focus change on both backends. Record palette changes, cursor behavior, recovery, loaded paths and frame pacing. The probe stress timings cannot establish a WineD3D performance comparison.

For now, `make crossover` builds and runs only the redistributable probes. The project logs must show the game-local DLL, Metal host, exact pixels and a successful drain. Remove the printed temporary test directory after the probes close. No existing game bottle needs changes.
