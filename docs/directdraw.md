# DirectDraw coverage

What Stage 1 covers after the review in session 52. "Works" means implemented and checked by the probes in tests/windows/ddraw_flip. Anything else is refused with a DirectDraw error and logged once.

## Devices, versions 1, 2, 4 and 7

| Methods | State |
| --- | --- |
| Creation through DirectDrawCreate, DirectDrawCreateEx, DirectDrawEnumerate and COM | Works. COM finds LegacyMetal through the component folder. A DLL placed only beside a game is not found by COM |
| CreateSurface, DuplicateSurface, CreateClipper, CreatePalette | Works. 1, 2 and 4-bit palettes are refused |
| EnumDisplayModes, SetDisplayMode, RestoreDisplayMode, GetDisplayMode | Works. Modes are logical. Eleven classic sizes are always listed |
| EnumSurfaces | Works, including one possible surface for a description |
| SetCooperativeLevel, TestCooperativeLevel, RestoreAllSurfaces | Works. Focus and device window flags for several monitors are refused |
| GetCaps, GetAvailableVidMem, GetDeviceIdentifier, GetFourCCCodes, Compact | Works. 64 MB of video memory are reported. No FourCC formats |
| GetScanLine, GetVerticalBlankStatus, WaitForVerticalBlank, GetMonitorFrequency | Works with simulated timing. Event waits are refused, as Microsoft documents |
| GetGDISurface, FlipToGDISurface, GetSurfaceFromDC | Works |
| StartModeTest, EvaluateMode | Refused. Listed for Stage 6 |

## Surfaces, versions 1, 2, 3, 4 and 7

| Methods | State |
| --- | --- |
| Lock, Unlock | Works, with up to 16 separate rectangles. The desktop primary allows one lock |
| Blt | Works for copies, scaling, fills, mirrors, keys, 16 raster operations and all RGB formats. Rotation, alpha, pattern operations and copies to indexed surfaces are refused |
| BltFast | Works |
| Flip, GetFlipStatus, GetAttachedSurface, EnumAttachedSurfaces | Works for up to eight back buffers, targets and intervals |
| SetColorKey, GetColorKey, SetClipper, SetPalette and their queries | Works |
| GetDC, ReleaseDC | Works in all five formats and on the primary |
| IsLost, Restore | Works for focus loss, minimizing and mode changes |
| SetSurfaceDesc, private data, uniqueness values, PageLock, GetDDInterface | Works |
| AddAttachedSurface, DeleteAttachedSurface | Return the documented errors. Depth buffers belong to Stage 4 |
| Priority and level of detail | Return the documented error until textures exist |
| Overlays, BltBatch | Refused. Capabilities report no overlays. Listed for Stage 6 |

## Still open in Stage 1

- Several locks on the desktop primary.
- Child windows and overlapping windows inside a clipped client.
- Dialogs and other GDI drawing over a fullscreen picture.
- Restoring a window from the AppKit thread, and older macOS releases.
- A comparison of pixels and results with real Windows.
