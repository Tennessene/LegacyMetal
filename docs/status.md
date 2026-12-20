# Session 2

The original [missing export](logs/next.log) is resolved. The first DirectDraw 1 windowed path passes on CrossOver x86 WoW64 and x64. See [compatibility and logs](compatibility.md#stage-1-session). No installation into an existing bottle or runner was required.

- Passing commands were `make -j4 hosts all test-ddraw`, `make crossover`, `make test` and `tools/audit.sh`.
- Supported scope is DirectDrawCreate by name and ordinal 6, IUnknown identity, normal cooperative level, one primary, HWND clipper, whole-surface XRGB32 system-memory locks and a full-client Blt. The normal path uses asynchronous Metal submissions. The diagnostic path checks every drawable pixel.
- Remaining gap — offscreen destination Blt and rectangular locks return DDERR_UNSUPPORTED. The next x86 test should lock a 7×3 surface, write distinct columns, copy six columns one pixel right on the same surface, then verify the original six values and untouched left edge. Run it against the builtin control and the project DLL. Follow with source rectangles, destination clipping and BltFast.
- Other formats, additional interfaces, loss/restore, exclusive Flip, GDI, games and non-CrossOver runners remain open. ARM64 Wine presentation needs a verified driver adapter. See [runner boundaries](architecture.md#runner-boundaries).

## Progress tracking

The tracking baseline passed `make progress check-progress`, `make test hosts test-ddraw` and a localhost browser preview. Implementation work continues with the overlapping copy test above.
