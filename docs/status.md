# Session 37

[Game startup calls](compatibility.md#game-startup-calls) passed on CrossOver x86 and x64. The [order of work](../PLAN.md#order-of-work) now follows real games.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover-offscreen`, `make crossover`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- StarCraft was not run. A file name search of the Mac, its CrossOver bottles and Schnitzel Pfannen found no copy, installer or disc image.
- Next, run original StarCraft once a copy is available. Without one, start DirectDraw 4 and 7 interface discovery, which the second game needs.
- Vertical blank timing is simulated. It has the right rate and no fixed phase to the display. DDSCL_MULTITHREADED remains unsupported.
- [Bounded uploads](compatibility.md#bounded-source-uploads) from session 36 still copy the full source after GDI writes and flips. Improve this only if a game profile shows the cost. A game that writes outside its locked rectangle could show stale pixels.
- DirectDraw 2 reports zero video memory. System-memory queries and VGA flags remain unsupported.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Initially maximized and child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Release the logical primary before changing modes. Only the default adapter is exposed. The host supports one active window.
- Desktop primary locks require a client-contained rectangle. Whole-screen desktop locks and conversion to packed destinations remain open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host together for bridge v6. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

Original StarCraft 1.16.1 or older, installed from the owner's disc or files. Later free versions have a different renderer and may not call DirectDraw at all. Confirm this from the executable's imports first.

Work on a copy in a disposable bottle under /private/tmp. Put the x86 `ddraw.dll` beside the game and set `ddraw` to native for that program only. Deleting the bottle undoes everything. The log must show the game-local DLL, the Metal host and any `LegacyMetal unsupported` lines.

Check the title screen, menus, one map with scrolling, palette animation, the cursor, one switch to another app and back, and a clean quit. Compare speed with WineD3D only after that works.
