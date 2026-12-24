# Compatibility

Probe v1 on macOS 27.2.1, Apple M5. CrossOver 26.3.0.39832 with a fresh win10_64 bottle.

| Test | Selection | Observed result | Evidence |
| --- | --- | --- | --- |
| x86 DirectDraw 1 control | ddraw=b | Builtin DLL, 32-bit RGB, pitch 640. Lock, Unlock, clipper and 30 Blt calls succeeded. Backend and displayed colors unverified. | [Control](logs/control.log) |
| x86 WoW64 bridge | Temporary DllPath, no graphics override | Metal on x86_64, 30 presentations and exact drawable reads, clean close | [x86](logs/metal32.log) |
| x64 bridge | Same | Metal on x86_64, 30 presentations and exact drawable reads, clean close | [x64](logs/metal64.log) |
| Native arm64 | No runner | Metal clear passed | [Native](logs/native.log) |
| Stock Wine | Unavailable then | Tested later | [Stock Wine](#stock-wine) |
| Schnitzel | No app launch | Untested | [Notes](schnitzel.md) |

For each Metal window the client moved from (104,150) to (234,210). Ten frames measured 492×356 and twenty measured 652×476. No tolerance was used. [Direct imports](logs/imports.log) exclude other graphics APIs from the project dependencies. A loaded-module trace, Metal capture and visual comparison after composition remain open. No games or project DirectDraw entry points tested.

## Stage 1 session

Same M5 and CrossOver version, new disposable win10_64 bottle. The earlier table describes the original Stage 0 run. Regression logs are available for the [builtin control](logs/stage1/control.log), [x86 bridge](logs/stage1/metal32.log) and [x64 bridge](logs/stage1/metal64.log).

| Runner and translator | Guest → host | Selection and outcome |
| --- | --- | --- |
| CrossOver 26.3, Rosetta and WoW64 | x86 → x86_64 | [Game-local ddraw=n](logs/stage1/ddraw-i386.log), direct Metal. 30 exact presentations, COM tests and teardown passed |
| CrossOver 26.3, Rosetta | x64 → x86_64 | [Game-local ddraw=n](logs/stage1/ddraw-x86_64.log), direct Metal. 30 exact presentations, COM tests and teardown passed |
| CrossOver 26.3, Rosetta and WoW64 | x86 → x86_64 | [Async stress](logs/stage1/async.log), 140 successful Blt submissions and drain, no readback |
| Native macOS | arm64 | [Clear and shader test](logs/stage1/native.log), 3×2 input to 137×91 texture, 12,467 exact pixels |
| ARM64 Wine or CrossOver with FEX or CrossArch | x86 and x64 → arm64 | Untested for each combination. Host compiles, window ABI unverified |
| Optional ARM64EC | x64 → arm64 | Untested. No matching runner or comparison profile |

Both verified DirectDraw runs changed the first pixel after frame 15. The harness checked 15 red samples and 15 updated samples, two client sizes and a clean drain. Each presentation compared all GPU output pixels with the submitted XRGB rows using integer nearest-neighbor mapping. An initial Stage 0 attempt lacked a timestamp. Keeping the probe topmost and pumping startup messages resolved it in the final run. The exact cause remains unknown.

The async measurement covers client rectangle lookup and Blt wall time including drawable backpressure. After 20 warmup submissions, 120 samples at 652×476 gave 16.5478 ms median and 16.8811 ms p99. This is one local observation, with one bridge submission per frame. It does not measure CPU time or prove a speedup. See [direct dependencies](logs/stage1/imports.log). No game, post-composition screenshot, driver trace or Metal capture was tested.

## Offscreen copies

CrossOver 26.3 on the same M5, win10_64 disposable bottle. The original x86 DLL [returned 80004001](logs/offscreen/before.log) for a same-surface copy. The [builtin x86 control](logs/offscreen/control.log), [project x86](logs/offscreen/ddraw-i386.log) and [project x64](logs/offscreen/ddraw-x86_64.log) now pass the same exact 7×3 XRGB32 tests. They cover horizontal and vertical overlap, lock offsets across two pitched rows, full and partial fills and unkeyed BltFast. The project probes also check oversized rectangles, coordinate overflow and locked sources. The [x86 stress run](logs/offscreen/async.log) completed 140 submissions and drained successfully.

System-memory operations use the authoritative CPU surface. The existing presentation path still uploads to Metal. Primary subrectangles, keyed copies, arbitrary clipping, additional formats and game behavior remain unverified.

## Color keys and transparent sprites

CrossOver 26.3, Rosetta, same M5, disposable win10_64 bottle. The [previous x86 build](logs/keys/before.log) failed on GetColorKey. The new [x86](logs/keys/ddraw-i386.log) and [x64](logs/keys/ddraw-x86_64.log) project DLLs passed stored source and destination keys, combined keys, inclusive override ranges, removal, invalid arguments and overlapping keyed copies. A white diagonal cross on transparent magenta was copied over all four color regions. The probe compared all 19,200 source pixels before presentation, then verified 30 Metal drawables per architecture. The [async test](logs/keys/async.log) still uses the original pattern without diagnostic readback.

The [builtin x86 control](logs/keys/control.log) returned success for DDBLT_KEYDEST with only a destination key set but left the seven background pixels unchanged. Both project builds wrote only where the destination matched. The test accepts this specific discrepancy only in the builtin run. The project uses the destination's own key, consistent with Microsoft's [Blt documentation](https://learn.microsoft.com/en-us/windows/win32/api/ddraw/nf-ddraw-idirectdrawsurface7-blt). This reference covers revision 7. Native Windows revision 1 behavior remains unverified.

Stored keys use a single RGB value. A multi-value DDCKEY_COLORSPACE request returns DDERR_NOCOLORKEYHW as observed on this runner. Blt override ranges work independently of stored keys. Missing keys on BltFast are a known difference. The project returns DDERR_INVALIDPARAMS, while an exploratory builtin call succeeded. Other pixel formats, primary keyed writes and overlay keys remain open.

## Offscreen stretch and clipping

CrossOver 26.3 on the M5, disposable win10_64 bottle. The [previous DLL](logs/stretch/before.log) returned 80004001 for a 3×2 to 7×5 stretch. The [builtin x86 control](logs/stretch/control.log) and game-local [x86](logs/stretch/ddraw-i386.log) and [x64](logs/stretch/ddraw-x86_64.log) DLLs passed ten shared 9×7 pixel comparisons. These include a one-pixel border, offset source, 3× scaling, shrinking, keyed scaling, split regions, clipped fills, negative origins, clipped copies and overlapping self-stretch. Each test checked all 63 pixels. Both project builds also passed a clipped self-copy spanning two strips and a nine-rectangle region.

The explicit clipper copies caller data, returns filtered rectangles and rejects BltFast when attached. Project-only checks cover malformed region lengths and short output buffers. An exploratory builtin call with a short buffer returned success and size zero. LegacyMetal returns DDERR_REGIONTOOSMALL and the required size. Native Windows comparison is still open.

Each project run separately verified 30 full-client drawable presentations. The [async run](logs/stretch/async.log) drained 140 submissions. The new scaling comparisons inspect CPU-readable offscreen memory. They do not verify partial primary updates or game performance. See [direct imports](logs/stretch/imports.log).

## Windowed primary updates

CrossOver 26.3 on the M5 with a disposable win10_64 bottle. The first baseline attempt missed a drawable timestamp. A [repeat with the previous build](logs/primary/before.log) reached the offset rectangle and returned 80004001. The [builtin x86 control](logs/primary/control.log) passed the edge, offset-stretch and fill comparisons.

The project [x86](logs/primary/ddraw-i386.log) and [x64](logs/primary/ddraw-x86_64.log) DLLs each verified 31 full drawable presentations and eight partial updates. The source was overwritten immediately after the background draw. Four edge updates uploaded 100, 60, 112 and 56 bytes, a completely outside draw submitted nothing, and a clipped stretch uploaded 24 bytes. A solid fill uploaded four bytes. Each partial update still copied the retained texture into the drawable on the GPU. These counts measure source transfer size only.

The probe checked full-client pixels through a read-only lock, then checked a 3×2 sublock, a busy error and rejection of an out-of-client read. The project retained the common top-left area through a resize from 652×476 to 684×500 and back. New pixels were cleared to black. This resize policy is a project choice. No native Windows comparison or game test was run.

The [x86 asynchronous probe](logs/primary/async.log) ran the primary checks after the timed 140 submissions with diagnostic verification disabled. Explicit read locks still synchronize. Both original bridge regressions passed on [x86](logs/primary/metal32.log) and [x64](logs/primary/metal64.log). See [imports](logs/primary/imports.log).

## Indexed offscreen palettes

The [previous DLL](logs/palette/before.log) rejected the 13×5 indexed surface. The [x86 builtin control](logs/palette/control.log) returned a pitch of 16 bytes and passed index copies, keys, fill, stretching and palette attachment. Both indexed blits to the RGB primary returned success but left the sampled region unchanged. Windows behavior remains unverified.

The project [x86](logs/palette/ddraw-i386.log), [x64](logs/palette/ddraw-x86_64.log) and [asynchronous x86](logs/palette/async.log) probes compared 65 primary pixels before and after changing two palette entries and repeating Blt. All source indices stayed unchanged. A separate full stretch retained its original colors when the palette changed before primary readback. The verified runs each checked 32 full presentations and 10 partial updates. Each indexed upload used 65 index bytes and 1,024 palette bytes. See the [import audit](logs/palette/imports.log).

The DLL rejects entry ranges exceeding 256. An exploratory builtin SetEntries accepted a two-entry write starting at 255. The regression probes only request that invalid write from the project DLL.

## Packed RGB offscreen surfaces

The [x86 control](logs/packed/control.log) reported 16 bits per pixel and 40 bytes per row for both 17×5 surfaces. The RGB555 masks were 7c00/03e0/001f and RGB565 used f800/07e0/001f. An initial comparison using bit replication differed at 10 and 25 pixels respectively. Rounding each normalized channel to the nearest byte matched all 85 samples per format.

The [x86](logs/packed/ddraw-i386.log), [x64](logs/packed/ddraw-x86_64.log) and [asynchronous x86](logs/packed/async.log) probes passed the same color ramp, subrectangle lock, fill, keyed BltFast and stretch checks. The DLL rejected invalid green masks and copies between the two formats. Both verified runs checked 32 full presentations and 12 partial updates, with 170 bytes uploaded per packed update. The [native ARM64 test](logs/packed/native.log) covered full and cropped rendering, including the unused high bit in RGB555. See the [import audit](logs/packed/imports.log). Packed primary display modes and real games remain untested.

## BGR24 offscreen surfaces

The [x86 control](logs/bgr/control.log) returned a 56-byte pitch for 17 BGR24 pixels. The [x86](logs/bgr/ddraw-i386.log), [x64](logs/bgr/ddraw-x86_64.log) and [asynchronous x86](logs/bgr/async.log) probes checked subrectangle locks, a fill, a cropped keyed copy, all 85 primary colors and stretches from padded and overlapping sources. The verified uploads contained 255 bytes. The [native ARM64 test](logs/bgr/native.log) covered full and cropped rendering. See the [import audit](logs/bgr/imports.log).

## Writable primary locks

The [x86 control](logs/locks/control.log), [x86](logs/locks/ddraw-i386.log), [x64](logs/locks/ddraw-x86_64.log) and [asynchronous x86](logs/locks/async.log) runs compared the complete client after writing 11×3 pixels and again after editing three of those pixels with a read-modify-write lock. Each verified update uploaded 132 bytes. The project probes also checked invalid unlock pointers, double unlock, conflicting access flags and busy blits. See the [import audit](logs/locks/imports.log).

## Offscreen GDI access

The [x86 control](logs/gdi/control.log), [x86](logs/gdi/ddraw-i386.log), [x64](logs/gdi/ddraw-x86_64.log) and [asynchronous x86](logs/gdi/async.log) tests read a lock write through GetPixel, checked FillRect and SetPixelV via Lock, then read a DirectDraw fill through a second DC. All 18 pixels in the final primary crop matched. Duplicate DC acquisition, a lock during DC ownership and duplicate release returned DDERR_DCALREADYCREATED, DDERR_SURFACEBUSY and DDERR_NODC respectively.

An exploratory builtin GetDC succeeded during an existing lock. LegacyMetal returns DDERR_SURFACEBUSY to keep the lock pointer valid during the initial migration. Primary and non-XRGB32 DCs remain unsupported. The [import audit](logs/gdi/imports.log) includes GDI32 for the requested memory DC operations.

## Windowed color keys

The [x86 control](logs/primary-keys/control.log) matched a stretched sprite with a stored source key and an edge-clipped source override. With a stored destination key the builtin Blt returned success and left the entire primary unchanged. The project [x86](logs/primary-keys/ddraw-i386.log), [x64](logs/primary-keys/ddraw-x86_64.log) and [asynchronous x86](logs/primary-keys/async.log) runs checked both source cases, a destination mask and combined override ranges against full-client expectations. The project requires a matching destination and excludes matching source pixels. Native Windows comparison remains open. The [ARM64 checks](logs/primary-keys/native.log) exercised source keys in each layout. See the [import audit](logs/primary-keys/imports.log).

## Windowed offscreen flips

The [builtin control](logs/chains/control.log), offscreen Metal [x86](logs/chains/ddraw-i386.log) and [x64](logs/chains/ddraw-x86_64.log) probes created two- and three-surface chains. Each checked attachment identity and enumeration, flip status, every buffer after rotation and the primary crop after each presentation. A targeted triple-buffer flip preserved the middle surface. Project coverage also included active locks and DCs, GDI mapping rotation and reacquiring the front through a surviving attachment. See the [import audit](logs/chains/imports.log).

The builtin control rejected creation of a primary flip chain in normal cooperative mode with DDERR_NOEXCLUSIVEMODE. Exclusive mode remains untested.

The display turned off during the [x64 Stage 0 run](logs/chains/metal64.log), which failed its presentation timestamp check. The remaining visible probes did not run. A separate test build used a hidden HWND and private Metal textures to compare 58 complete frames on each guest architecture. Those checks cover rendering and readback only.

## Display mode queries

The [x86 control](logs/modes/control.log), [x86](logs/modes/ddraw-i386.log) and [x64](logs/modes/ddraw-x86_64.log) probes reported 42 modes and a 1470×956 XRGB32 desktop at 60 Hz on this machine. They checked current-mode matching, refresh filtering, an impossible width, callback cancellation and creating an offscreen surface with the current pixel format. These values depend on the runner and monitor. No display settings changed.

## Window clip queries

The [x86 control](logs/clipper/control.log) and [x86 project probe](logs/clipper/moved.log) checked the standalone clipper export at ordinal 7, empty hidden regions, filtered window bounds, moving and hiding a popup, then removing the window. The latter used the offscreen Metal host with Win32 windows shown. The [hidden x86](logs/clipper/ddraw-i386.log) and [hidden x64](logs/clipper/ddraw-x86_64.log) runs also tested short buffers.

## Capability queries

The [control](logs/caps/control.log), [x86](logs/caps/ddraw-i386.log) and [x64](logs/caps/ddraw-x86_64.log) probes checked four capability structure sizes and verified that bytes beyond each size stayed intact. They also checked repeated initialization, system-memory blit status and Restore on an intact surface. Project probes checked the reported masks, zero FourCC count and invalid sizes. A successful Restore on an intact surface does not demonstrate recovery from loss.

## Offscreen conversion to XRGB32

The [control](logs/mixed/control.log), [x86](logs/mixed/ddraw-i386.log) and [x64](logs/mixed/ddraw-x86_64.log) runs matched 85 full-copy samples each for RGB555, RGB565 and BGR24. Keyed stretches matched for BGR24. The control copied the four transparent samples in both 16-bit layouts. LegacyMetal compares the original source value before conversion, preserving the destination at those positions. Both project guests also checked indexed BltFast with a changed palette and source key. Native Windows comparison remains open.

## Full-client upload reuse

In the first 30 draws of the 160×120 probe the source changes once, halfway through. The [previous x86](logs/mixed/ddraw-i386.log) and [previous x64](logs/mixed/ddraw-x86_64.log) runs each copied 2,304,000 bytes to Metal. The [new x86](logs/reuse/ddraw-i386.log) and [new x64](logs/reuse/ddraw-x86_64.log) runs each copied 153,600 bytes. All 30 draws were still rendered and compared, including a resize. This measures transfer bytes for a specific workload. It gives no game frame-rate estimate.

The same probes checked invalidation after fills, writable locks, GDI changes and BltFast. The [native probe](logs/reuse/native.log) additionally changed only the high word of a content identifier and only the palette of an indexed frame. The [offscreen asynchronous x86 run](logs/reuse/async.log) exercised slot reuse and readback after releasing the source. Visible version 5 presentation still needs verification.

## Indexed and packed GDI access

The [x86 control](logs/packed-dc/control.log), [x86](logs/packed-dc/ddraw-i386.log) and [x64](logs/packed-dc/ddraw-x86_64.log) probes accessed two 13×5 indexed surfaces sharing a palette. After each edit both DCs returned the new color. A GDI write to the final pixel stored the expected index. The probes also checked every pixel after writing the last pixel of a 17×5 RGB555, RGB565 or BGR24 bitmap. Live palette edits during DC ownership and primary DCs remain open.

## Primary client GDI

The [control](logs/primary-dc/control.log), [x86](logs/primary-dc/ddraw-i386.log) and [x64](logs/primary-dc/ddraw-x86_64.log) probes read previously blitted colors, filled a rectangle, released and reacquired the primary DC and wrote a final pixel. All 18 sampled colors matched, including untouched neighbors. Lock returned DDERR_SURFACEBUSY during DC ownership. Only the clipped window client is available through this DC.

## Virtual display modes

Both [x86](logs/virtual/ddraw-i386.log) and [x64](logs/virtual/ddraw-x86_64.log) hidden guests selected 320×200 indexed mode, flipped a primary chain and changed a palette entry twice, once during a read-only lock. All 64,000 indices stayed at seven. The harness checked the nine leading output colors across the indexed sequence and 640×480 RGB565, BGR24 and XRGB32 modes. It also compared the complete Metal render targets, checked invalid mode requests and restored desktop queries. This test does not switch the OS mode, demonstrate fullscreen window ownership or exercise focus loss.

## Palette-only upload cost

The [x86](logs/palette-reuse/ddraw-i386.log) and [x64](logs/palette-reuse/ddraw-x86_64.log) runs each verified 76 offscreen frames. The two palette-only draws in the indexed sequence each transferred 1,024 bytes of color data, compared with 65,024 bytes per edit in the [earlier run](logs/virtual/ddraw-i386.log). The [native check](logs/palette-reuse/native.log) verified that changing the palette kept the same upload slot and preserved previously submitted colors outside a later patch. The [asynchronous x86 test](logs/palette-reuse/async.log) also verified delayed primary readback after a palette edit.

### Clip change polling

The [x86](logs/clip-change/ddraw-i386.log) and [x64](logs/clip-change/ddraw-x86_64.log) probes checked first and repeated polls, duplicate and malformed lists, replacement and removal, hidden HWND attachment and detachment. These are project behavior tests. Visible moves and hiding still need a display run.

### Visible bridge v5 retest

The [control](logs/adapters/control.log) and Stage 0 [x86](logs/adapters/metal32.log) and [x64](logs/adapters/metal64.log) probes passed with an awake display. The [x86](logs/adapters/ddraw-i386.log) and [x64](logs/adapters/ddraw-x86_64.log) project probes each verified 41 full presentations and 26 updates. Both polled clip changes while showing, moving, resizing and hiding a window. The [x86 asynchronous probe](logs/adapters/async.log) submitted 140 blits and drained.

The project probes looked up the four adapter enumeration exports by name and ordinal 9 through 12. They exercised both callback return values, device creation from the returned GUID, invalid flags and null callbacks. No secondary displays were enumerated.

### Visible mode transitions

The [first run](logs/visible-modes/before.log) failed on the first palette submission after releasing the windowed primary with the display awake. After retaining the view, the [x86](logs/visible-modes/ddraw-i386.log) and [x64](logs/visible-modes/ddraw-x86_64.log) runs verified 50 full drawable presentations and 26 partial updates each. Both rotated double and triple offscreen chains, copied the front into a visible window, then presented indexed flips, palette-only changes and RGB mode changes inside the same window. The [native test](logs/visible-modes/native.log) confirmed a malformed reset is rejected and a replacement primary reads black while keeping the command queue. Physical fullscreen remains untested.

### Focus recovery

The visible [x86](logs/focus/ddraw-i386.log) and [x64](logs/focus/ddraw-x86_64.log) probes transferred activation to a second Win32 window. They verified that both surfaces reported loss and rejected a flip, lock, fill and DC request. Restoration while inactive failed. After reactivation the implicit back buffer rejected independent restoration. Restoring the front presented the previous indexed color, and the next flip showed the expected alternate color. These tests exercise same-thread activation. Cross-process focus changes and physical fullscreen remain unverified.

### Fullscreen flips

On the Apple M5 with CrossOver 26.3, the [x86](logs/fullscreen/ddraw-i386.log) and [x64](logs/fullscreen/ddraw-x86_64.log) project DLLs each presented eleven 1470×956 Metal drawables with exact readback. The tests covered 320×200 indexed flips, palette changes, same-thread activation loss, 640×480 RGB modes and a hidden 320×200 primary shown before its first fill. Window bounds and styles matched after mode restoration, normal cooperative level and final release. The [hidden x86](logs/fullscreen/hidden-i386.log) and [hidden x64](logs/fullscreen/hidden-x86_64.log) probes stayed hidden.

Fullscreen here means the DirectDraw exclusive cooperative level and a client covering the Win32 monitor. No physical resolution change was requested. Readback verifies the drawable before macOS composition.

### Cross-process activation

CrossOver 26.3 on Apple M5 ran the [x86](logs/process/ddraw-i386.log) and [x64](logs/process/ddraw-x86_64.log) project probes with a private Metal host. Each process launched a separate helper, verified its foreground PID, observed DDERR_SURFACELOST on both buffers and DDERR_NOEXCLUSIVEMODE on an early restore. After the helper closed, a read lock blocked restoration until unlock. Both probes verified the retained front and the following flip, with 79 exact private targets each. The helper took 6,015 ms and 3,271 ms to acquire the foreground in this run.

The [visible run](logs/process/process-visible.log) and [retry](logs/process/process-retry.log) both failed to obtain the first x86 Stage 0 presentation timestamp. These logs are independent of the activation result. The private targets do not verify presentation or switching to a native macOS application.

### Visible presentation retest

CrossOver 26.3 on Apple M5 intermittently omitted the first drawable timestamp in [x86 DirectDraw](logs/visible-retest/first-attempt-i386.log), [x64 DirectDraw](logs/visible-retest/second-attempt-x64.log) and [x86 Stage 0](logs/visible-retest/third-attempt-metal32.log). The third run stopped before a trial pause in the DirectDraw probe could execute. That pause was removed.

Flushing size changes on the submitting thread alone gave one complete pass followed by a [zero or negative timestamp](logs/visible-retest/size-only-metal32.log) on the first Stage 0 frame. The callback arrived before the timeout. After synchronizing attachment on the AppKit thread as well, three consecutive x86 Stage 0 launches each presented 30 frames.

In the full retest, the [control](logs/visible-retest/control.log), [x86 Stage 0](logs/visible-retest/metal32.log) and [x64 Stage 0](logs/visible-retest/metal64.log) passed. [x86 DirectDraw](logs/visible-retest/ddraw-i386.log) and [x64 DirectDraw](logs/visible-retest/ddraw-x86_64.log) each verified 53 full presentations and 26 updates, including cross-process foreground loss and restoration. The [asynchronous x86 probe](logs/visible-retest/async.log) submitted 140 blits and drained. A [second independent bottle](logs/visible-retest/repeat.log) passed the same suite. These runs do not isolate the original cause or measure the effect of other applications.

### Minimized exclusive windows

CrossOver 26.3 on Apple M5 ran the [x86](logs/minimize/ddraw-i386.log) and [x64](logs/minimize/ddraw-x86_64.log) visible probes. Each presented 55 full frames and 26 partial updates. Minimizing the indexed primary made both buffers report loss. Flip and premature Restore failed as expected. After reopening, the same front color returned with a 1,024-byte palette upload, followed by the expected back-buffer color. The [native test](logs/minimize/native.log) checks that suspending the view retains pixels and the Metal queue.

Earlier x86 tests [kept the old view](logs/minimize/before.log), [waited longer](logs/minimize/retained-view.log) or [detached after reopening](logs/minimize/late-detach.log). Each missed the first restored presentation timestamp. [Full teardown during minimization](logs/minimize/full-detach.log) succeeded with a 65,024-byte upload. The final implementation suspends only the view.

For startup while minimized, the probes checked deferred fullscreen placement, zeroed 320×200 storage and the first RGB fill. The probe processes messages for at least 750 ms per transition, including the resize after Restore. [Submitting blank pixels during Restore](logs/minimize/early-restore.log) and [drawing immediately after Restore](logs/minimize/immediate-fill.log) both produced nonpositive timestamps in exploratory runs. The runtime skips the blank submission. The immediate first draw remains an open issue. The passing cases cover settled transitions. The independent [x86](logs/minimize/private-i386.log) and [x64](logs/minimize/private-x86_64.log) activation probes also verified 81 private Metal targets each.

### Immediate redraw after Restore

The [x64 geometry trace](logs/refresh/geometry.log) recorded matching layer and presentation bounds while the first color fill missed its timestamp. [One display callback](logs/refresh/one-callback.log) also left an intermittent failure. The restored view now waits through one complete display interval before acquiring its first drawable on the tested host.

The [control](logs/refresh/control.log), [Stage 0 x86](logs/refresh/metal32.log), [Stage 0 x64](logs/refresh/metal64.log), [DirectDraw x86](logs/refresh/ddraw-i386.log), [DirectDraw x64](logs/refresh/ddraw-x86_64.log) and [asynchronous x86](logs/refresh/async.log) passed on CrossOver 26.3 and Apple M5. A [second fresh bottle](logs/refresh/repeat.log) repeated the passes. Both DirectDraw guests verified 55 full presentations and 26 updates per run. Each logged two completed refresh waits, one per restored view. The startup case verified zeroed storage and a first fill of 0x2478ac without pumping messages or sleeping between Restore and Blt. Minimize and reopen animations still have time to settle before Restore.

## DirectDraw 2 device

The [builtin x86 control](logs/device2/control.log), [x86](logs/device2/ddraw-i386.log), [x64](logs/device2/ddraw-x86_64.log) and [asynchronous x86](logs/device2/async.log) probes round-trip between device versions, compare IUnknown pointers and query video memory. After releasing the version 2 interface, they copy a pixel from its offscreen surface into a version 1 surface and read it back.

Both LegacyMetal guests set a logical 640×480 RGB565 mode through version 2, select the current refresh rate, reject an unavailable rate and unsupported flags, then verify the unchanged mode through version 1. The control skips mode changes. The project checks zero reported video memory against GetCaps and rejects system-memory queries. No physical refresh change, VGA emulation or video-memory allocation was tested. Shared unsupported device methods remain open.

Stage 0 also passed on [x86](logs/device2/metal32.log) and [x64](logs/device2/metal64.log). See the [import audit](logs/device2/imports.log).

## Shared offscreen duplicates and surface enumeration

The [initial builtin x86 test](logs/duplicates/control-first.log) returned success for DuplicateSurface but read zero after writing 0x00112233 to the original. The [follow-up control](logs/duplicates/control.log) also recorded the reverse direction. Writing 0x00556677 to the duplicate left the original at 0x00112233. The control checks creation and lifetime and reports both pixel values. LegacyMetal requires shared pixels, following the [DirectDraw duplication semantics](https://learn.microsoft.com/en-us/windows/win32/api/ddraw/nf-ddraw-idirectdraw7-duplicatesurface).

The [x86](logs/duplicates/ddraw-i386.log), [x64](logs/duplicates/ddraw-x86_64.log) and [asynchronous x86](logs/duplicates/async.log) probes cover both device interfaces, both release orders, lock and DC exclusion, GDI remapping, independent keys and overlapping row and stretch copies. The probe rejects duplication of the primary. Duplicate tests cover XRGB32 system memory. Packed and indexed duplicates need separate tests.

The same project probes enumerate existing surfaces, select and exclude matches by dimensions and caps, cancel early and drop application references inside a callback. Each delivered surface follows the [DirectDraw enumeration reference rule](https://learn.microsoft.com/en-us/windows/win32/api/ddraw/nf-ddraw-idirectdraw7-enumsurfaces). CANBECREATED is unsupported. Native Windows parity remains unverified.

Stage 0 passed on [x86](logs/duplicates/metal32.log) and [x64](logs/duplicates/metal64.log). See the [import audit](logs/duplicates/imports.log).

## Indexed duplicates and primary readback

The native Metal probe [reproduced the extra upload](logs/indexed-duplicates/native-before.log) after readback. The [updated probe](logs/indexed-duplicates/native-after.log) reads a pixel, enlarges the client and verifies both the old edge and the newly exposed black column. Reusing six unchanged indices after the read now transfers only the 1,024-byte palette.

The initial [x86 GDI check](logs/indexed-duplicates/ambiguous.log) assigned identical RGB values to indices 1 and 3. Using distinct colors removes that ambiguity while retaining exact index comparisons. On [x86](logs/indexed-duplicates/ddraw-i386.log) and [x64](logs/indexed-duplicates/ddraw-x86_64.log), two surfaces share 13×5 indices and use different palettes. The test checks all 65 converted XRGB32 pixels on each pass. The first draw after readback uploads only the alternate palette. After each of two GDI writes, the next draw through the peer transfers 1,089 bytes. The byte counts measure data submitted to Metal, not frame rate.

The [asynchronous probe](logs/indexed-duplicates/async.log) also checks the GDI and CPU results. RGB555, RGB565 and BGR24 tests write the final pixel through a duplicate and verify all 85 pixels through the original after releasing the writer. The [builtin control](logs/indexed-duplicates/control.log) uses a single surface for those writes because of its earlier duplication divergence. See [Stage 0 x86](logs/indexed-duplicates/metal32.log), [Stage 0 x64](logs/indexed-duplicates/metal64.log) and the [import audit](logs/indexed-duplicates/imports.log).

## Bounded source uploads

CrossOver 26.3 on Apple M5, in disposable win10_64 bottles. A probe edits a 16×8 XRGB32 source and redraws the full client after each step. The [previous runtime](logs/bounded/before.log) produced correct pixels but copied all 512 bytes after every edit.

| Step before the full draw | Before | After |
| --- | ---: | ---: |
| One pixel | 512 | 4 |
| One pixel through a duplicate | 512 | 4 |
| Two distant pixels, one through each duplicate | 512 | 312 |
| 4×2 fill | 512 | 80 |
| One pixel after primary readback | 512 | 4 |
| One pixel after drawing another source | 512 | 512 |
| One pixel through GDI | 512 | 512 |

Unchanged draws and read-only locks still copy nothing. Visible [x86](logs/bounded/ddraw-i386.log) and [x64](logs/bounded/ddraw-x86_64.log) runs each verified 70 full presentations and 26 partial updates. Hidden [x86](logs/bounded/private-i386.log) and [x64](logs/bounded/private-x86_64.log) and activation [x86](logs/bounded/activation-i386.log) and [x64](logs/bounded/activation-x86_64.log) runs matched the same sizes. The [asynchronous x86](logs/bounded/async.log) run checked the resulting pixels through primary readback. Stage 0 passed on [x86](logs/bounded/metal32.log) and [x64](logs/bounded/metal64.log). See the [builtin control](logs/bounded/control.log) and [import audit](logs/bounded/imports.log).

The [native ARM64 test](logs/bounded/native.log) covers all five formats, unaligned rows, palette-only edits, rejected and abandoned versions, alternating sources, a partial client draw, a primary reset and 200 randomized draws per format, most still in flight. These are transfer sizes. Frame time was not compared.

## Game startup calls

CrossOver 26.3 on Apple M5, in disposable win10_64 bottles. The probe follows a typical 640×480 256-color game. It sets the mode, creates a flip chain, fades a palette against the vertical blank, moves a sprite on the visible surface and flips back to the GDI surface. The visible [x86](logs/startup/ddraw-i386.log) and [x64](logs/startup/ddraw-x86_64.log) runs each verified 78 full presentations and 26 partial updates. Hidden [x86](logs/startup/private-i386.log) and [x64](logs/startup/private-x86_64.log) and activation [x86](logs/startup/activation-i386.log) and [x64](logs/startup/activation-x86_64.log) runs matched. See the [import audit](logs/startup/imports.log).

This sequence is written from general DirectDraw usage. It was not captured from StarCraft and does not show that StarCraft runs.

## StarCraft shareware 1.01

The first real game. Blizzard's 1998 Windows demo, SCDemo.exe, SHA-256 c979399d8543917bb091266fbd12c1e1d8631647231163cf5ac931ef4de9cb83. CrossOver 26.3 on Apple M5, x86 DLL beside the game in a disposable bottle. The bottle ran in a macOS sandbox without network access or access to personal files. The game loads ddraw.dll through storm.dll and uses a 640×480 256-color mode.

| Check | Result |
| --- | --- |
| Title menu, animation, name entry, text screens and palette fades | Worked |
| Tutorial map, transparent dialog, minimap, mining and edge scrolling | Worked |
| Losing focus and returning | Paused and resumed |
| Exit through the game menu | Clean, host drained |
| Pointer position | Wrong at first, then fixed |

A [run with private Metal targets](logs/starcraft/verified.log) compared 6,055 frames with the game's own pixels. There were no mismatches and no unsupported calls. The [first visible run](logs/starcraft/visible.log) had verification off. A visible run with verification matched 442 frames, then [stopped getting presentation timestamps](logs/starcraft/occluded.log) while another app covered the window. That affects verification only.

The game reads pointer positions as 640×480 pixels while the desktop is 1470×956. The pointer moved too fast and reached dead zones. The runtime now confines it to the mode's area. The clip region was confirmed in the game, and the [visible x86](logs/starcraft/ddraw-i386.log) and [x64](logs/starcraft/ddraw-x86_64.log) probes check the limits.

StarCraft rewrites the whole screen for each update, so 308,224 bytes upload each time. Bounded uploads do not help it. It submitted about 100 updates per second during verification. Game speed and frame rate were not measured, and there is no WineD3D comparison. That run stretched the picture across the display. Sound, movies, multiplayer, longer play and the full 1.16.1 game are untested.

## Picture shape

The [native ARM64 test](logs/shape/native.log) checks box sizes for eight mode and client combinations. In all five formats it verifies bars that replace an earlier full picture, retained reads and a client that shrinks past the box. Hidden [x86](logs/shape/private-i386.log) and [x64](logs/shape/private-x86_64.log), visible [x86](logs/shape/ddraw-i386.log) and [x64](logs/shape/ddraw-x86_64.log) and activation [x86](logs/shape/activation-i386.log) and [x64](logs/shape/activation-x86_64.log) probes verified every pixel, including the bars. See the [import audit](logs/shape/imports.log).

The StarCraft demo then ran from the menu into the tutorial map at 4:3 on the 1470×956 desktop. A click at mode position 220,160 selected the Command Center drawn there, and the game exited cleanly. That run was checked by eye from window captures, without pixel verification.

## StarCraft call timing

A timing DLL measured each DirectDraw call the demo made in the tutorial map, with the pointer idle, moving and scrolling the map for about eight seconds each. The game window stayed in front. See the [full tables](logs/pacing/starcraft-timing.log).

| In the idle phase | Before | After, two runs |
| --- | ---: | ---: |
| Median screen unlock | 16.38 ms | 0.04 ms |
| Share of time inside unlock | 90% | 2% and 15% |
| Screen updates per second | 57 | 165 and 155 |
| Palette updates per second | 3.2 | 12.5 and 11.5 |
| Game processor time over 20 s | 3.9 s | 17.7 s and 15.9 s |

Before the change every unlock waited for the display refresh. That also slowed the palette animation, so the game itself was being held back. Direct writes now skip the wait and flips keep it. Some calls still take up to one refresh. The game no longer sleeps inside the wait, so it uses far more processor time. In both later runs, DirectDraw calls shorter than 1 ms took 1.0% to 2.4% of the time in every phase. Longer calls, which probably wait for a free drawable, took 1% to 40%. The rest passed in the game's own code, so its loop accounts for most of the processor time. Work on other threads was not separated.

CrossOver's builtin DirectDraw loaded WineD3D and the macOS OpenGL engine. Its locks also waited about 16.6 ms and the game used 20.7 s of processor time over 20 s. Its window was black in the virtual desktop used to protect the real display mode, so those numbers do not support a performance claim. A second builtin run did not exit and was closed.

Hidden, visible and activation probes passed on [x86](logs/pacing/ddraw-i386.log) and [x64](logs/pacing/ddraw-x86_64.log). The [first visible attempt](logs/pacing/first-visible-attempt.log) lost its first Stage 0 timestamp while the leftover builtin game was still running. The rerun passed after closing it.

## Skipped pictures

The same StarCraft scene ran twice with the host showing at most one direct write per refresh. See the [full tables](logs/skip/starcraft-timing.log).

| Both runs | Display wait removed only | With skipping |
| --- | ---: | ---: |
| Longest unlock in any phase | 29.2 ms | 0.12 ms |
| Share of time in unlock while scrolling | 9% and 40% | 0.3% |
| Pictures shown and skipped over the whole run | not counted | 2,803 and 6,955, 2,842 and 6,967 |

The game kept submitting 164 to 260 updates per second. It now uses a full processor core, 20.4 s over 20 s. DirectDraw calls take 0.3% of its time, so that load is the game's own loop. Work on host threads was not separated.

The [native test](logs/skip/native.log) checks the limit, the delayed last picture, and reads, partial draws and flips that follow a waiting picture. The hidden, visible and activation suites passed on [x86](logs/skip/ddraw-i386.log) and [x64](logs/skip/ddraw-x86_64.log). They verify every picture and therefore do not skip. The [asynchronous run](logs/skip/async.log) does.

## DirectDraw 4 and 7

The probes create a version 7 device through DirectDrawCreateEx and check COM identity across five surface versions, version 2 descriptors, locks, keyed copies, DCs, duplicates, enumeration and flip chains. A 320×240 16-bit primary then flips three times through version 7. Visible runs verified 82 full presentations and 26 partial updates each on [x86](logs/ddraw7/ddraw-i386.log) and [x64](logs/ddraw7/ddraw-x86_64.log). Hidden, activation and [Schnitzel engine](logs/ddraw7/schnitzel-i386.log) runs passed. No game has used these versions yet.

The same session found that a late timer could show an extra picture right after another one. The [native test](logs/ddraw7/native.log) failed in 3 of 12 repeats before the fix and in none of 60 after it.

## Cave Story 1.0.0.6

The second real game. It is the Japanese freeware version from its author's site, dou_1006.zip, SHA-256 68d0dfab0afa2bfb0c6f750638d6a8883576cbbe33f65be8ff51d74272d0eea0. It ran in the same sandboxed CrossOver 26.3 bottle as StarCraft with the x86 DLL beside the game. No change to LegacyMetal was needed.

| Check | Result |
| --- | --- |
| Fullscreen 640×480, intro, first room, dialog and pause screen | Worked, 1,286 pictures matched exactly |
| Windowed 640×480 with a menu bar | Worked, [590 pictures matched exactly](logs/cavestory/verified.log) |
| Japanese text drawn by GDI | Correct with LC_ALL=ja_JP.UTF-8 |
| Exit by Escape and by closing the window | Process ended |

It asks only for DirectDraw 1, so versions 4 and 7 still have no game test. It exits without releasing DirectDraw, so the host prints no drain message. Sound, movement feel, saving and longer play are untested.

## Common game requests

These gaps were chosen from general knowledge of old 2D games, not from a failing game. The probes check every pixel on [x86](logs/loose/ddraw-i386.log) and [x64](logs/loose/ddraw-x86_64.log), with hidden, activation and [Schnitzel engine](logs/loose/schnitzel-i386.log) runs. Visible runs now verify 83 full presentations and 29 partial updates.

- Blt mirrors left to right, top to bottom or both, with scaling, keys, palettes and overlapping surfaces. SRCCOPY, BLACKNESS and WHITENESS work. Other raster operations return DDERR_NORASTEROPHW and are logged.
- Surfaces without a stated purpose become plain offscreen surfaces. Color keys can be set at creation. Chains hold up to eight back buffers. Palette usage flags are accepted.
- A windowed primary works without a clipper, with BltFast, and with locks or fills that reach outside the window. Only pixels inside the game's own window are shown. The rest of the desktop reads as black.

## ZSNES 1.51

The first program found that uses DirectDraw 7, from the project's SourceForge page, zsnesw151.zip, SHA-256 855375a2bff44993322e495732498d0278a82590affd912bc54738b61a662d86. Only its own menu was used. No game image was loaded or downloaded.

| Mode | First result | After the fixes |
| --- | --- | --- |
| 512×448 window | Worked, 1,190 pictures exact | Unchanged |
| 512×448 D window | Refused to start without video memory | 1,104 pictures exact |
| 640×480 DR and S fullscreen | Shrank to a 640×480 window after the first picture | Covers the monitor, 686 and 694 pictures exact |

- The program sizes its own window to the mode it sets. The runtime now covers the monitor again before each picture.
- Surfaces requested in video memory are now created in ordinary memory and report the requested placement. GetCaps still reports no video memory.
- A thin black line at the bottom of its window also appears with CrossOver's builtin DirectDraw.
- The menu was only displayed. Input, sound and emulation are untested.

## Mode changes with an existing primary

A program can switch resolution, for example between its menu and play, before it releases its primary. This used to return [DDERR_SURFACEBUSY](logs/mode-change/before.log). The expected results come from Microsoft's documentation and Wine's public ddraw tests, not from a run on Windows.

- SetDisplayMode and RestoreDisplayMode succeed. The primary and its back buffers are lost and keep their old size. Restore returns DDERR_WRONGMODE until the program returns to their mode.
- A desktop primary created before the first mode is lost in the same way. Asking for the current mode loses nothing.
- A locked buffer or an open DC on the primary still blocks the change with DDERR_SURFACEBUSY. That is a project choice. The sources did not settle this case.
- The pointer stayed confined to the old area after a change to a larger mode. This was found by reading the code, and the visible probes now check it.
- Ordinary offscreen surfaces keep their pixels. Windows may lose those in video memory.

The probe switches between 400×300 at 16 bits and 512×384 at 32 bits. Visible [x86](logs/mode-change/ddraw-i386.log) and [x64](logs/mode-change/ddraw-x86_64.log) runs verified 86 full presentations and 29 partial updates each. [Hidden](logs/mode-change/private-i386.log), [activation](logs/mode-change/activation-i386.log) and [Schnitzel engine](logs/mode-change/schnitzel-i386.log) runs passed. No game has exercised it yet.

## Several locks on one surface

A program can lock separate parts of a surface at the same time and release them in any order. The second lock used to return [DDERR_SURFACEBUSY](logs/several-locks/before.log). Microsoft's Unlock page allows this and pairs each Unlock with its Lock.

- Versions 1 to 3 pair them by pointer and versions 4 and 7 by rectangle. With several locks held, a missing or wrong name returns DDERR_INVALIDPARAMS or DDERR_INVALIDRECT. A sole lock is released without checking the rectangle, as before.
- Overlapping rectangles return DDERR_SURFACEBUSY, even for reading. The documentation does not settle that case, so it is a project choice. Copies, DCs, flips and mode changes also wait until every lock ends.
- The limit is 16 locks. Reaching it is logged.
- The desktop primary in a window still allows one lock. A duplicate cannot lock while the other surface holds one.

The probe holds three locks, releases them out of order and checks all 192 pixels. It then writes two distant parts of a visible 384×288 surface and checks that one picture follows the last Unlock. Visible [x86](logs/several-locks/ddraw-i386.log) and [x64](logs/several-locks/ddraw-x86_64.log) runs verified 88 full presentations and 29 partial updates each. [Hidden](logs/several-locks/private-i386.log), [activation](logs/several-locks/activation-i386.log) and [Schnitzel engine](logs/several-locks/schnitzel-i386.log) runs passed. No game has exercised it yet.

## Rerun after sessions 47 and 48

Both games ran again on December 22, 2026 with the build that has mode changes with an existing primary and several locks. CrossOver 26.3 on Apple M5, in the same sandboxed bottle.

| Game | Checked run | Visible run |
| --- | --- | --- |
| StarCraft shareware | Menu, tutorial map, scrolling and exit. [7,879 pictures exact](logs/game-rerun/starcraft.log) | Map shown at 4:3, clean exit |
| Cave Story, fullscreen | [1,072 pictures exact](logs/game-rerun/cavestory.log), closed with Escape | Title and pause screen shown at 4:3, closed with Escape |

The checked runs use private Metal targets. The visible runs were checked by eye from window captures. StarCraft took the focus while Cave Story was open. Cave Story then ignored Escape until it was active again, and closed normally. This rerun did not confirm Cave Story beyond its title and pause screens. Sound and longer play remain untested.

## Stage 1 gaps

These were chosen from the open method list, not from a failing game. The [probes failed first](logs/stage1-gaps/before.log). Expected results come from Microsoft's documentation where it is specific.

| Feature | Checked behavior |
| --- | --- |
| Program memory | CreateSurface with DDSD_LPSURFACE and SetSurfaceDesc on versions 3 and 7. Writes without a lock are seen, row padding stays untouched, fills, copies and DCs reach the memory |
| Raster operations | 14 operations that ignore the pattern, scaled, on XRGB32. Pattern operations and other operations on the desktop primary return DDERR_NORASTEROPHW |
| RGB formats | All 12 pairs of 15, 16, 24 and 32 bits, plain, keyed and at double width. Copies to indexed surfaces remain unsupported |
| Private data | Copied, IUnknown and volatile data, sizes, removal and uniqueness values |
| Cooperation | Normal level without a window, and level changes with a primary. Leaving a display mode loses the primary, and the desktop primary survives |
| Flips | Intervals up to four refreshes. Visible verification runs took about 4.5 refreshes per flip for an interval of three, so the pace without verification is unknown |

Copies that name SRCCOPY on the desktop primary [failed during development](logs/stage1-gaps/desktop-copy-before.log) and are now tested. Adding other surfaces to a chain, overlays, mode tests and EnumSurfaces for possible surfaces remain unsupported.

Visible [x86](logs/stage1-gaps/ddraw-i386.log) and [x64](logs/stage1-gaps/ddraw-x86_64.log) runs verified 93 full presentations and 29 partial updates each. [Hidden](logs/stage1-gaps/private-i386.log), [activation](logs/stage1-gaps/activation-i386.log) and [Schnitzel engine](logs/stage1-gaps/schnitzel-i386.log) runs passed. On the same build, [StarCraft](logs/stage1-gaps/starcraft.log) matched 8,183 pictures and [Cave Story](logs/stage1-gaps/cavestory.log) 926. Neither game is known to use these features.

## Stock Wine

Wine 11.23 (devel) for macOS from [Gcenx](https://github.com/Gcenx/macOS_Wine_builds/releases/tag/11.23), wine-devel-11.23-macos-x64.tar.xz, SHA-256 65b8b5c9a3efce2c9048e3f1210d2e16800266fd641b4ed608a74332fad23a40. It is not signed. It runs through Rosetta from an unpacked folder with new prefixes. Run the suites with `make stock`, `make stock-offscreen` and `make stock-activation` and ENGINE set to its wine folder.

| Check | Result |
| --- | --- |
| Stage 0 window test | 30 exact pictures each on [x86](logs/stock-wine/metal32.log) and [x64](logs/stock-wine/metal64.log) |
| Visible probes | 93 full presentations and 29 partial updates each on [x86](logs/stock-wine/ddraw-i386.log) and [x64](logs/stock-wine/ddraw-x86_64.log) |
| Hidden and activation probes | Passed on [x86](logs/stock-wine/private-i386.log) and x64 |
| Cave Story | Correct picture. [668 pictures exact](logs/stock-wine/games.log), then a crash when quitting after a new game was started |
| StarCraft shareware | 4 exact pictures, then a crash inside Wine |

- Both crashes were traced and neither comes from LegacyMetal. Cave Story's heap is damaged 2.9 seconds in with Wine's own DirectDraw too, and stays healthy on CrossOver. StarCraft stops at the same instruction with Wine's own DirectDraw. The cause inside Wine 11.23 is unknown. See the [comparison](logs/stock-wine/games.log).
- The control run with Wine's own DirectDraw did not finish within five minutes, so `make stock` skips it.
- Wine windows with a menu bar, child windows and high-resolution mode are untested with the new view.

The host change was checked again on [CrossOver](logs/stock-wine/crossover-i386.log) and [Schnitzel's engine](logs/stock-wine/schnitzel-i386.log). The first visible Schnitzel run lost one presentation timestamp on x64 and the rerun passed.

## FreakOut and Outpost

Two games from the book Tricks of the Windows Game Programming Gurus by André LaMothe, with source. They came from [this repository](https://github.com/johangardhage/retro-book-trickswindowsgamegurus) at commit 1d90b85e567d7c3fb6f7e63e1b3fbc27b254cf5a. Its MIT license names the port's author, and no explicit license for the original files was found, so they stay out of this repository.

FREAKOUT.EXE SHA-256 93e2d3d5e06dd8a2bc9e295ef5b5972a29c2660c83bad73bb20f633eaf08c0ec. OUTPOST.EXE SHA-256 83e4e557b177362bd665b6b3f3f6fe1a367b09b427507357562dbc5524d7ba68.

| Game | CrossOver | Stock Wine 11.23 | Schnitzel's engine |
| --- | --- | --- | --- |
| FreakOut, moving the paddle and breaking bricks | 241 pictures exact | 206 exact | 206 exact |
| Outpost, flying, shooting and scanner | 588 exact | 374 exact | 384 exact |

Their source creates the device with DirectDrawCreateEx and uses version 7 surfaces. FreakOut flips a primary chain. Outpost adds keyed sprites, surface locks and text through GetDC. Both accept the keyboard and exit with code 0. No unsupported call was logged. Visible runs were checked by eye. Sound, longer play and finishing a level were not tested. See the [counts](logs/stage1-audit/games.log).

## Startup requests

Found while reviewing the method list. The [probes failed first](logs/stage1-audit/before.log).

- This Mac's display lists no mode below 960×600, so a program that searches for 640×480 found nothing. Eleven sizes from 320×200 to 1280×1024 are now listed in 8, 16 and 32 bits.
- Creating DirectDraw through COM failed. It now works when Wine loads LegacyMetal from the [component folder](logs/stage1-audit/component-com.log), as Schnitzel does. A DLL beside the game is not found this way.
- Video memory was reported as zero. It is now 64 MB, minus the surfaces that ask for it.
- Surfaces with 8 bits of alpha keep their alpha through locks and copies. It is not displayed.
- Raster operations work on the desktop primary.

Visible runs verified 93 full presentations and 30 partial updates each on [x86](logs/stage1-audit/ddraw-i386.log) and [x64](logs/stage1-audit/ddraw-x86_64.log). Hidden, activation, [Schnitzel engine](logs/stage1-audit/schnitzel-i386.log) and [stock Wine](logs/stage1-audit/stock-i386.log) runs passed. On the same build StarCraft matched 8121 pictures and Cave Story 230.

## Windows over the picture

- A button in a clipped game window was hidden under the picture. It is [visible](logs/windows/child-button.png) now on CrossOver, stock Wine and Schnitzel's engine, checked by eye. The probes check the shape sent to the host while a child is clipped, moved and removed.
- A message box over a fullscreen picture is a window of its own in front of the game. While it was active, LegacyMetal refused 307 of 391 pictures and Wine's DirectDraw 272 of 364, both with DDERR_SURFACELOST.
- The desktop primary takes several separate locks, including one that reaches outside the window.
- A window that was maximized covers the monitor in fullscreen and returns maximized to its exact place.

After the maximize step the next picture [never reached the display](logs/windows/pause-before.log), in 5 of 5 repeats on stock Wine and also on CrossOver. No window state explained it. Repeating the last picture until macOS confirms one fixed it on both. This adds one or two refreshes to the first picture after half a second without one.

Visible runs verified 93 full presentations and 39 partial updates each on [x86](logs/windows/ddraw-i386.log) and [x64](logs/windows/ddraw-x86_64.log). Hidden, activation, [Schnitzel engine](logs/windows/schnitzel-i386.log) and [stock Wine](logs/windows/stock-i386.log) runs passed. The [games](logs/windows/games.log) matched 9060 pictures. Cave Story missed its quit key once in eight runs and exited in the other seven.

## Direct3D 9 device

The first step of the [Direct3D 9 plan](direct3d9.md) runs. A program can create a device, clear, copy, lock, reset and present. The logs linked here also contain the [later draw tests](#direct3d-9-triangles-and-textures).

| Run | Result |
| --- | --- |
| CrossOver, stock Wine 11.23, Schnitzel's engine, hidden | Pass on x86 and x64 |
| The same, visible | Pass on x86 and x64, 37 checked pictures each, with display timestamps. Logs for [CrossOver](logs/d3d9/crossover-d3d9-i386.log), [stock Wine](logs/d3d9/stock-d3d9-i386.log) and [Schnitzel's engine](logs/d3d9/schnitzel-d3d9-i386.log) |
| Loaded from the component folder on Schnitzel's engine | Pass on [x86](logs/d3d9/builtin-i386.log) and [x64](logs/d3d9/builtin-x86_64.log). Run by hand, not part of a make target |
| Wine's and CrossOver's own d3d9.dll, x64 | Pass the common checks. They cannot enter 640x480 on this display |

- The [probe](../tests/windows/d3d9/probe.c) compares every pixel it reads back. Scaled and 16-bit pictures are only checked outside the picture area on screen, which is what exact=0 means in the logs.
- It found four bugs, now fixed. Every Reset was refused. Closing one device deleted the textures of all others. Leaving fullscreen gave the picture the size of the screen. Without vsync, pictures waited for the display.
- 240 pictures without vsync took 2.0 to 5.5 seconds and now take [about 0.04](logs/d3d9/crossover-pace.log). At most one per refresh is shown, and the last one always appears.
- With vsync, 240 pictures took 3.1 to 4.0 seconds, so some runs were faster than 60 per second. The cause was not examined.
- LegacyMetal refuses three copies between memory pools that Wine accepts. The documentation forbids them.
- Stock Wine searches its own folder first, so the component folder has no effect there. Its own d3d9.dll crashed with the x86 probe in that run.
- Untested or missing are focus loss to another program, several monitors, calls from several threads, rotation of several back buffers, the x87 precision setting and multisampling.

## Direct3D 9 triangles and textures

Step 2 of the [plan](direct3d9.md) runs on CrossOver, stock Wine 11.23 and Schnitzel's engine, hidden and visible, on x86 and x64. No game has run yet.

- The [draw probe](../tests/windows/d3d9/draw.h) checks every pixel of strips, lists, fans, indices, culling, transforms, viewports, two vertex streams, thirteen texture formats, mip levels, three address modes, alpha test, color mask, scissor, dynamic buffers and drawing into a texture. Sixteen texture operations and seven blends are checked at one pixel, within 2 of 255.
- A smooth triangle differs from the calculated colors by at most 1 of 255.
- Wine's and CrossOver's own d3d9.dll pass the same draw checks on x64, with small rounding differences allowed.
- 200,000 draws in 100 pictures cost about 0.7 microseconds each on [CrossOver](logs/d3d9/crossover-pace.log), including sending them to Metal. All of them used the same state, so this is a best case.
- Lighting, generated and transformed coordinates and bump mapping [came later](#direct3d-9-the-rest-of-stage-2).
- Untested are point sprites and point sizes, wireframe, lines, linear and anisotropic filtering, border and mirror-once addressing, specular, the TEMP register, separate alpha blending, half-float and packed vertex types, and shared vertex use from several threads.

## Direct3D 9 shaders

Step 3 of the [plan](direct3d9.md) runs on CrossOver, stock Wine 11.23 and Schnitzel's engine, hidden and visible, on x86 and x64. The [translator](../shaders/dxso.h) is ported from mtld3d under its [zlib license](../NOTICES.md). No game has run yet.

- The [shader probe](../tests/windows/d3d9/shader.h) assembles 44 pixel and 12 vertex shaders of models 1.1 to 3.0 with the runner's own d3dcompiler. One pixel of each is checked, within 3 of 255, against a color worked out by hand. One vertex and pixel shader pair is compiled from HLSL.
- Shaders also work together with the fixed vertex and pixel pipelines, and model 3 values that share a register reach the right inputs.
- Wine's own d3d9.dll gives the same colors except in four cases, on stock Wine and CrossOver. They are a predicate with different lanes, calls of subroutines in both stages, and a register shared by two values. LegacyMetal follows the documentation there. It was not compared with real Windows.
- A test with 8 million damaged shaders under the address sanitizer passes. It first found a crash, which is fixed. `make test` runs 500,000.
- Textures in vertex shaders, clip planes and point sprites [came later](#direct3d-9-the-rest-of-stage-2). Bump mapping, texm3x and depth instructions of model 1 were [tested later](#direct3d-9-the-remaining-calls).

## Direct3D 9 depth and state

The first part of step 4 of the [plan](direct3d9.md) runs on CrossOver, stock Wine 11.23 and Schnitzel's engine, hidden and visible, on x86 and x64. Wine's and CrossOver's own d3d9.dll pass the same [tests](../tests/windows/d3d9/depth.h) on x64. No game has run yet.

- Every pixel is checked for the eight depth comparisons, hidden surfaces, partial depth clears, stencil marks, two-sided stencil, depth from a pixel shader, depth bias, and two render targets with their own color masks.
- One pixel is checked for four float formats, sRGB on reading and writing, linear and exponential fog by depth, linear fog by vertex and by distance.
- State blocks of all states, recorded blocks, automatic depth buffers with Reset, event queries and cursors pass. The cursor's look on screen was not checked. State blocks for one side were [tested later](#direct3d-9-the-remaining-calls).
- An event query answered at once here. It [waits since session 73](#direct3d-9-the-remaining-calls).
- Occlusion queries give the [exact number of pixels](logs/d3d9/occlusion.log). Checked are hidden parts, draws that write nothing, two queries that overlap, a clear and a read in between, 150 queries in a row, and one released while it counts. Wine's and CrossOver's own d3d9.dll return an old number for the overlapping ones. Counts across a change of render target are untested. Time stamps [came later](#direct3d-9-the-remaining-calls).
- Depth buffers use 32-bit floats for every format. Depth textures [came later](#direct3d-9-the-rest-of-stage-2).

## Direct3D 9 cube and volume textures

They run on CrossOver, stock Wine 11.23 and Schnitzel's engine, hidden and visible, on x86 and x64. The [tests](../tests/windows/d3d9/solid.h) also pass on Wine's and CrossOver's own d3d9.dll.

- All 24 corner texels of a cube are found in the direction that the documentation gives, on two levels, also with a model 1 shader and with the fixed pipeline. Drawing into each face works.
- Volume textures return the right slice, also after a lock of a part.
- Automatic mip levels follow locks and drawing. LegacyMetal averages the stored colors and Wine averages in linear light. Direct3D leaves this to the driver.
- Compressed cube and volume textures and levels of volumes [pass](logs/d3d9/pools.log) since session 73, as on CrossOver's own.

## Direct3D 9, the rest of Stage 2

Most of what was missing runs on CrossOver, stock Wine 11.23 and Schnitzel's engine, hidden and visible, on x86 and x64, and hidden on stock Wine 11.0. The [checks](logs/d3d9/stage2.log) compare with values from the documented formulas. Wine's and CrossOver's own d3d9.dll give the same results, except where noted.

| Part | Checked |
| --- | --- |
| [Lights](../tests/windows/d3d9/light.h) | Directional, point and spot lights with range, attenuation and both cones, highlights, material sources, scaled normals, lights in state blocks |
| Coordinates | Transforms, division, coordinates from position, normal, reflection and a sphere map, bump mapping, fog by range |
| Clip planes and points | Planes with and without a vertex shader, point sizes, their limits, scaling by distance, sprites |
| [Several samples](../tests/windows/d3d9/more.h) | Two and four samples with depth, partial clears and copies, and a back buffer with four |
| GetDC, windows | GDI drawing in four formats, a second window, moving back buffers |
| [Depth textures](../tests/windows/d3d9/shadow.h) | Shadow maps that compare, plain depth, depth that is read while it is tested |
| Shaders | Textures in vertex shaders, repeated draws, divided coordinates in model 1 |
| [Threads](../tests/windows/d3d9/ex.h) | Four threads create, fill, draw and release at once. Without the locks the same test crashes |
| 9Ex | Objects, modes, ResetEx that keeps surfaces and states, FLIPEX, PresentEx |

- Differences are in what is allowed. Wine hands out a DC for surfaces that cannot be locked, takes lockable targets with several samples, has no WaitForVBlank and keeps no palettes.
- A brightness curve is checked pixel by pixel in the native test. On screen it only counts in fullscreen and was not looked at.
- WaitForVBlank and GetRasterStatus work out the time from the refresh rate and do not know the real start of a refresh. GetFrontBufferData returns the last picture of the window and leaves the rest of the desktop black. It is untested.
- What this section listed as missing was [built in session 63](#direct3d-9-the-remaining-calls).
- Halo has a mode for the old pipeline, started with -useff. In session 62 its rifle and soldiers were missing on LegacyMetal and on CrossOver's own Direct3D. They [appear now](#direct3d-9-the-remaining-calls) on LegacyMetal.
- Halo's normal mode still looks right and averages 49 frames per second in its benchmark.

## Direct3D 9, the remaining calls

Session 63 built the calls that the list above still named. They run on CrossOver, stock Wine 11.23 and Schnitzel's engine, on x86 and x64. The [checks](logs/d3d9/stage2.log) use values worked out from the documented formulas. Where Wine has the same feature, its own d3d9.dll was compared.

| Part | Checked | Wine's own |
| --- | --- | --- |
| [ProcessVertices](../tests/windows/d3d9/vertices.h) | Places, lights, coordinates, fog, shaders of models 1 and 3, small types, values that are copied or kept | Agrees on places and colors. Lights, shaders and layouts were only run on LegacyMetal |
| Blended vertices | One to four matrices, matrices named by each vertex, normals | Agrees |
| Moving between two shapes | Places and normals | Ignores it |
| Border colors | Hard and soft edges, one axis, alpha, volumes, shadow maps, shaders | Agrees, except for gray textures, where it spreads the red part |
| [Depth copies and time stamps](../tests/windows/d3d9/shadow.h) | Whole depth buffers with stencil, a pause of 30 ms | Agrees on copies, has no time stamps here |
| [Old shader instructions](../tests/windows/d3d9/rare.h) | All texture and depth instructions of model 1 | Agrees, except for texm3x3tex with a flat texture |
| Shaders | Inputs and outputs chosen in a loop in model 3, 8192 constants with software vertex processing | Agrees on the first, has only 256 constants |
| Small states | Sample masks, corners as points, premodulation, state blocks for one side | Ignores sample masks. Premodulation was not compared |
| [Palettes, locked depth](../tests/windows/d3d9/keep.h) | P8 and A8P8 with changing palettes, D16_LOCKABLE and D32F_LOCKABLE | Has neither |
| 9Ex memory | Textures and vertex buffers shared by two devices, textures over program memory, ComposeRects | Agrees on the first two, ComposeRects was not compared |
| [Patches](../tests/windows/d3d9/curves.h) | Rectangles with three bases, triangles, patches kept under a number, normals and coordinates that a patch makes | Has none |
| Rounded triangles, coordinates that wrap around | Lists, indices, both pipelines, clip planes | Has neither |

- Halo's old mode uses ProcessVertices to pose its characters. The rifle, the soldiers and dropped weapons now [appear](logs/halo/old-pipeline.log). It hands over a layout that is not on the screen, so a shader's places must stay as they are. That was found in the game, not in the documentation.
- Speed was only measured with macOS in low power mode, which halves it. Halo's benchmark [averaged](logs/halo/low-power.log) 22 frames per second with this build and 23 with the one before, one run each. The old mode averaged 15, and 23 since ProcessVertices no longer waits. Without low power mode the new build is not measured yet.
- Halo covers the game with shaders that Stage 2 asks for. It covers the old pipeline only in part. Even with -useff, [209 of 223 kinds of draws](logs/halo/pipelines.log) use a vertex shader, and only 14 are fixed on both sides.
- In Halo's old mode the figures look darker than in its normal one. Its shader makes no normals for them, so light has little to work with. Whether real Windows shows them the same is not known.
- There was no real Windows to compare with. Where Wine lacks a feature, only the documentation and our own calculation stand behind the result.
- The documentation does not say which edge of a patch each segment number means. LegacyMetal starts at the first row and goes around. This only shows when the numbers differ.
- Patches, rounded triangles and wrapped coordinates are worked out on the processor. Wrapped coordinates also wait for the graphics card, so many such draws in a picture are slow. ProcessVertices only waits when the program reads the result, or when the target has small number types, needs copied values or is shared.
- Rounded triangles work when a program uses them, but they are not reported as available, since they are slow and later cards did not have them.

Session 73 compared [memory pools and queries](logs/d3d9/pools.log) with CrossOver's own d3d9.dll, which passed all of these checks. It showed faults here, now fixed:

- UpdateTexture moved the whole texture every time. It moves what changed since the last update. Another target gets everything, and so does a source over memory of the program.
- D3DLOCK_NO_DIRTY_UPDATE and AddDirtyRect did nothing. A managed texture still goes over as a whole when it is first used, which TrackMania relies on. Only later writes wait. After EvictManagedResources Windows would send everything again, which LegacyMetal does not do.
- Event queries were always done at once. They wait for the graphics card now. Since session 74 they no longer divide the work of a picture, unless a program asks before its end.
- Asking a query that still counts is refused, and priorities of managed resources are kept.

Session 74 checked [what the device says about itself](logs/d3d9/promises.log), hidden on the three engines. Offered formats, samples and conversions are made and used, 1,050 pairs of blend factors, every stencil operation, texture operation and vertex element are compared with their formulas, and the largest numbers are tried out. CrossOver's own d3d9.dll passes the same formulas, except for coordinates that are mirrored once. Faults this showed, now fixed:

- Depth formats were offered as cubes and volumes, and palettes as plain surfaces, but could not be made. Conversions were offered into formats that nothing can draw into.
- Plain surfaces in video memory lost their pixels in a lock when nothing can draw into their format, such as L8 and DXT1. They keep them, and can be copied to each other. UpdateSurface left the memory of dynamic textures behind.
- The vertex element DEC3N had 0 instead of 1 as its fourth value. UDEC3 works and is offered.
- D3DPRESENT_LINEAR_CONTENT was offered and ignored. The picture is converted to sRGB now.
- The format NULL, a target without colors for shadows, is offered as on a GeForce. It still uses memory.
- Shaders whose loops, conditions or calls do not fit together are refused when they are made, and not at the first draw. CrossOver's own makes them.
- A [random row of 6,000 commands](../tests/windows/d3d9/order.h), with draws, copies, locks, releases and state blocks, matches a model on the processor each time it is read. So do draws and textures that are larger than what waits together.

Intervals of two, three and four refreshes showed 30 pictures in 1012, 1500 and 2000 ms at 60 Hz in the visible run on CrossOver.

Left out, with the reason:

| Call or state | Why |
| --- | --- |
| SetConvolutionMonoKernel | It belongs to an optional text filter. LegacyMetal does not report the filter, so programs have no reason to call it |
| Shared handles from another program | Every program has its own Metal side. Only devices inside one program can share |
| D3DRS_MULTISAMPLEANTIALIAS off | Metal cannot switch several samples off for a single draw. Such draws keep smooth edges |
| D3DFMT_S8_LOCKABLE, shared dynamic textures | Not built. They are refused, and a refused format is logged |
| Displacement maps, D3DRS_ADAPTIVETESS_Y | Optional, not reported as available |
| VCACHE and the developer queries | Optional. Cards answer that they are not available, and so does LegacyMetal |

## Pointer in fullscreen Direct3D 9

On Windows a fullscreen game changes the display's resolution, so window size, screen size and pointer positions all agree. LegacyMetal leaves the desktop as it is and stretches the picture. Since session 75 it gives the program matching answers while a fullscreen picture is up, in pe/d3d9/pointer.h. Direct3D 8 uses the same code.

- Changed for the program's own modules: GetCursorPos, SetCursorPos, GetCursorInfo, GetMessagePos, ClipCursor, GetClipCursor, GetClientRect and GetWindowRect of the game's window, the screen size of GetSystemMetrics, and the positions in mouse messages.
- The modules of Windows, DirectInput among them, still see the desktop.
- The real pointer is limited to the picture, without the black bars beside it.
- A position that a program sets is the one it reads back. Movements smaller than one of the game's pixels add up.
- [TrackMania](logs/trackmania/pointer.log) reads the size of its window as well as the position, so both have to match.
- Not covered: programs that look these functions up with GetProcAddress, modules loaded after the picture went fullscreen, mouse hooks of a program, and the size in WM_SIZE.

## Direct3D 8, the first part

d3d8.dll holds the project's Direct3D core and adds the older interface on top. It loads no d3d9.dll. The probe passes hidden on [CrossOver](logs/d3d8/crossover.log), [stock Wine 11.23](logs/d3d8/stock.log) and [Schnitzel's engine](logs/d3d8/schnitzel.log), on x86 and x64. CrossOver's own d3d8.dll gives [the same results](logs/d3d8/control.log) in every check that both take.

- Checked are the device, modes and capabilities, objects and their references, fixed-function squares with textures, indices with a base, depth bias, a vertex and a pixel shader by number, constants inside a vertex layout, two streams, copies of parts between memory, targets and textures, state blocks, and a reset in a window.
- A second round checks what was only written before: cube and volume textures with their levels as separate objects, lights and materials, stages with three arguments and a spare register, curved patches, rounded triangles, palettes, pixel shaders of models 1.1 to 1.4, layouts with short numbers and an address register, vertices worked out in advance, cursor, gamma, a second window, a back buffer with four samples, flips, fullscreen, and four threads on one device. All pass hidden on the three engines, on x86 and x64.
- CrossOver's own d3d8.dll agrees where it can. It has no patches and no palettes there, and copying a back buffer with several samples gives black. For these only the documented formulas stand behind the expected values.
- Comparing all starting states, capabilities and format answers with CrossOver's own found these faults, now fixed. The order of curved patches could not be set. State blocks left out the depth bias, and recording changed it at once. PATCHSEGMENTS and ZVISIBLE started with wrong values. A depth buffer smaller than its target and a view outside of it were accepted. Drawing in a window was not reported as possible.
- Pictures in memory can have formats that the card does not know, such as R8G8B8 and YUY2. The same formats work in Direct3D 9 for memory surfaces.
- One step of the old depth bias is one part in 65536 here. [CrossOver's own takes about one part in 16 million](logs/d3d8/answers.log). The difference is deliberate. DXVK uses nearly the same step as LegacyMetal, and d3d8to9 one of about a millionth for deep buffers. The first game draws shadows and glows with it, and they [look the same on both](#unreal-tournament-2003-demo).
- Layouts can ask a patch for its normal and coordinates.
- `make component` includes d3d8.dll. The hidden probe [passes from that folder](logs/d3d8/builtin.log) on Schnitzel's engine, with the hidden Metal side in place of the usual one. Run by hand, not part of a make target.
- Dashed lines (D3DRS_LINEPATTERN) work and are reported as possible. A dashed line has exactly the pixels of the whole one where the pattern has a bit, in every direction, for lists, strips, indices, flat colors, lines into the distance and the edges of wireframe triangles. The [visible probe](logs/d3d8/visible.log) checks this on the three engines.
- Some of its rules are assumptions, since CrossOver's own d3d8.dll ignores the state and there was no Windows of that time. The lowest bit comes first, the pattern goes on along a strip and starts again with every line of a list and every triangle, and a repeat factor of zero turns it off. OpenGL's line stipple works like this. No game is known here that uses it.
- Such draws wait for Metal to work out the vertices first, so many of them in a picture would be slow. This was not measured. A draw that reaches over more than a million vertices is drawn without its dashes.
- Not built: GetInfo, which answers that there is nothing.
- The [visible run](logs/d3d8/visible.log) passes on CrossOver, on x86 and x64, with fullscreen and a lost device. It also passes on [stock Wine 11.23](logs/d3d8/visible-stock.log) and [Schnitzel's engine](logs/d3d8/visible-schnitzel.log).
- The first game is the [demo of Unreal Tournament 2003](#unreal-tournament-2003-demo).
- The probe found a fault in Direct3D 9. A new device with its own depth buffer started with the depth test off, and only a Reset turned it on. Halo and TrackMania set it themselves. It is fixed and checked in both probes.

## Direct3D 7, the first part

ddraw.dll holds the project's Direct3D core now and adds Direct3D 7 on top, without loading another DLL of the project. The probe passes hidden and visible on [CrossOver](logs/d3d7/crossover.log), [stock Wine 11.23](logs/d3d7/stock.log) and [Schnitzel's engine](logs/d3d7/schnitzel.log), on x86 and x64. CrossOver's own ddraw.dll gives [the same results](logs/d3d7/control.log) in nearly all shared checks.

- Checked are devices and formats, starting values, states and their blocks, clears, depth, blending, alpha test, indices, vertex buffers, gathered vertices, textures in five formats and with a palette, mip levels, light, fog by distance, spheres in the view, vertices worked out in advance, drawing into a texture, two devices at once, pictures in a window, and fullscreen with flips.
- DirectDraw keeps every surface in ordinary memory. One that Direct3D uses also has a twin on the graphics card, and only one of them is newer at a time. The probe draws in turns with Direct3D, fills, copies and GDI on one surface.
- A drawn picture goes to the display without a detour through memory. The graphics card copies it into the buffer that DirectDraw's own pictures use, so scaling, partial copies on top and reading the display work as before. It is still fetched when the program locks it, and before a partial, mirrored or keyed copy to the display. [Measured](logs/early-present.log), this saves 1 to 2.7 ms for each picture in the three games.
- The window of a fullscreen game covers the desktop here, whatever mode it chose. A game that takes its size from the window gets views and positions scaled to its picture, which then fills the window.
- Differences from CrossOver's own: a texture in use counts one more reference, TEXTUREPERSPECTIVE starts switched on as documented, and textures with a palette show their colors, which CrossOver's own did not in this test.
- DirectDraw reports 3D now. The older versions are in the [next section](#direct3d-1-to-3-the-first-part).
- Also checked since the evening of December 23 are fog by table and by vertex, clip planes, stencil, compressed textures DXT1 to DXT5, bump maps in three formats, and cube textures with levels, by loading and by drawing on one side. CrossOver's own gives the same results in all of these. Gray and alpha textures in three formats work too, but CrossOver's own does not offer them, so only the documentation stands behind them.
- Copying a compressed picture to a plain one unpacks it, as on CrossOver's own. Since session 73 plain pictures can be [packed](logs/d3d7/packing.log) into DXT1 to DXT5, and compressed ones stretched, mirrored and copied with color keys or to places inside blocks. A gradient is off by 7.0 of 255 on average afterwards, and by 8.9 with CrossOver's own. Not built are filling and raster operations on compressed pictures, and copies into them through a clipper. These are logged when a program asks for them.
- The formats that came with DirectX 6 are left out of the lists for Direct3D 1 and 2, whose programs do not expect them. CrossOver's own does the same.
- Calls from several threads work when the program asks for them, see the next section. Not checked are spheres with other matrices.

## Direct3D 1 to 3, the first part

The three oldest versions stand on the device of Direct3D 7 in ddraw.dll. Their probe passes hidden and visible on [CrossOver](logs/d3dold/crossover.log), [stock Wine 11.23](logs/d3dold/stock.log) and [Schnitzel's engine](logs/d3dold/schnitzel.log), on x86 and x64. The [Tomb Raider II demo](#tomb-raider-ii-demo) uses Direct3D 2 and the [Monster Truck Madness trial](#monster-truck-madness-trial) uses execute buffers.

- Checked are discovery, viewports of both kinds, materials, lights, texture handles, matrices by number, execute buffers with every kind of vertex, branches and status, single vertices, the old ways to mix a texture in, color keys, loading textures, stages, vertex buffers and TransformVertices.
- CrossOver's own ddraw.dll agrees in most shared checks. It leaves out BeginIndexed, does not work out the clip status of an execute buffer, and does not use a matrix that was multiplied inside one. For these only the documentation as remembered stands behind our behavior.
- Textures with a color key work, also for Direct3D 7.
- Also built are patterns for triangles (stippling), stippled alpha, spans, picking, and drawing on surfaces with a palette or with three bytes for a pixel. [CrossOver's own](logs/d3dold/control.log) has none of these, so only the documentation as remembered stands behind them. Which end of a pattern's row comes first, and the exact pixels of stippled alpha, are our reading.
- On a surface with a palette, a drawn color becomes the number of the nearest color. Pixels that did not change keep their number, also when several have the same color. Such a picture is converted each time it is fetched, which costs time.
- LightElements is refused, because its documentation says that it was never there.
- One lock guards all calls of Direct3D and of the surfaces once a program asks DirectDraw for several threads or uses Direct3D 1 to 3. Calls that wait for the display or change it stay outside. Four threads on one device pass on the three engines, and fail without the lock.
- Since session 73 a clear copies the [depth picture behind a viewport](logs/d3dold/depth-picture.log), if one is set. It has to have 16 bits, and only what a program wrote into it counts, not what was drawn with it. CrossOver's own version does not have this.
- Raster operations while drawing are not built. The device reports that it has none, as programs have to ask first. The Ramp device is accepted and draws like the RGB one.

## Glide 2, the first part

Session 72, December 23, 2026. Logs: [CrossOver](logs/glide/crossover.log), [stock Wine](logs/glide/stock.log), [Schnitzel's engine](logs/glide/schnitzel.log).

- The probe passes hidden and visible on the three engines. Wine has no Glide, so it compares with values that it calculates from the published rules.
- It covers 792 ways to set the color and alpha units, 88 ways for the texture chips, blending, alpha test, chroma key, Z-buffer, W-buffer and bias, fog, all thirteen texture formats with palettes and NCC, perspective, levels in one chip and split over two, the detail factor, partial writes to texture memory, locks and regions of the frame buffer, swaps, both origins, saved states and a second start.
- The [Glide page](glide.md#glide-2-as-built) lists what is missing.
- The first run on a Mac takes longer, because Metal compiles about 1700 shaders. The hidden run is split into three parts for that.

## Glide 3, the first part

Session 72, December 23, 2026, in the same logs as Glide 2.

- The probe passes hidden and visible on the three engines. It covers the answers to questions, vertex layouts, all nine kinds of vertex arrays with culling, clip coordinates with viewport and depth range, two texture chips with coordinates and w of their own, mirroring, tables, shapes, levels, levels spread over texture memory, fog, the frame buffer, swaps, saved states and a second start.
- The units, texture formats and depth are the code of Glide 2, whose probe has every combination. They were not repeated.
- [Slave Zero](#slave-zero-demo) is its first game. The [Glide page](glide.md#glide-3-as-built) lists what is missing.

## Early Glide

Session 72, December 23, 2026, in the same logs as Glide 2.

- The probe of glide.dll passes hidden and visible on the three engines: a start without a window, triangles, textures, two chips, pointers into the frame buffer that a program keeps, 16 and 32 bits, both origins, writes through the pixel units and past them, regions, saved states, handing the display back, and swaps.
- The probes of Glide 2 and 3 check writes through the pixel units as well since then. Unreal Tournament and Slave Zero were played again for a short time on CrossOver with that code and look the same.
- All three versions also pass from the [component folder](schnitzel.md#glide-needs-a-placeholder) on Schnitzel's engine since session 73.
- No game has used glide.dll. The [Glide page](glide.md#early-glide-as-built) says what is uncertain about its names.

## Slave Zero demo

Session 72, December 23, 2026, on CrossOver only. The demo of June 1999, unpacked without its installer, its files unchanged except for settings. [Log](logs/glide/slave-zero.log).

- It finds its video modes through glide3x.dll by itself and plays in fullscreen at 640 by 480: intro, menu, and a mission with walking, turning and shooting. It uses both texture chips, the W-buffer, alpha test and blending. Nothing it asks for is missing.
- The program needs Windows 95 or 98. It switches interrupts off and on, which ends a program on every newer Windows and on Wine. The test launcher watches it as a debugger and passes over those two instructions, as the old systems did. Without that it does not start here, with any renderer. LegacyMetal itself does nothing about it.
- Its Direct3D version crashes with CrossOver's own ddraw.dll and runs with LegacyMetal's. Shapes, textures and lights agree at the same place. Direct3D is about twice as bright there, because the game doubles the light by blending in Direct3D and not in Glide. In Glide it asks for a gamma of 1.8 instead.
- The Direct3D version first showed stray colors on some parts at the start of a mission and over its pause menu. The game leaves old numbers in the highlight color of its vertices, and LegacyMetal began with highlights switched on. In Direct3D 3 they begin switched off, as the runners' own versions say, and only in Direct3D 1 and 2 on. Since then the pictures are clean.
- The Direct3D version ignored its gamma setting, because LegacyMetal had [no gamma control](#brightness-curve-of-directdraw). It follows it now.
- Not tried: sound was on but not listened to, speed was not measured, and long play, other sizes, losing the foreground, stock Wine and Schnitzel's engine are open. The license allows one computer and copies for backup, so copies for the other engines need the owner's word.

## Brightness curve of DirectDraw

Session 72, December 23, 2026. Logs: [CrossOver](logs/gamma/crossover.log), [stock Wine](logs/gamma/stock.log), [Schnitzel's engine](logs/gamma/schnitzel.log).

- Every surface has IDirectDrawGammaControl, and the capabilities say so. The curve counts in fullscreen, for pictures with 8, 16, 24 and 32 bits, and at once for the picture that is shown. Programs still read the colors that they drew.
- The probe checks 16 and 32 bits, hidden and visible on the three engines, on x86 and x64. CrossOver's own ddraw.dll cannot change the mode on this Mac, so it gave no comparison. 8 and 24 bits use the same code and were not checked with a curve.
- It is applied when a picture goes to the display. The suites of DirectDraw, Direct3D 1 to 3 and Direct3D 7 passed hidden and visible on the three engines, and the hidden activation suites on CrossOver and stock Wine. Tomb Raider II, Monster Truck Madness and Chicken Tournament look the same on stock Wine.
- One suite on Schnitzel's engine failed in 2 of 3 runs at first, because the new test went back to fullscreen in the same instant and macOS never showed that picture. The test waits 750 milliseconds now, as older ones do, and passed three times in a row.
- Calibration does not exist, and the flag for it changes nothing.

## Unreal Tournament demo of 1999

Session 72, December 23, 2026. Version 348, unchanged, without its installer and without a network. [Log](logs/glide/unreal-tournament.log).

- It plays through its Glide renderer in fullscreen on CrossOver, stock Wine and Schnitzel's engine: start of a match, walking, shooting, bots, messages and the menu.
- At first it drew one picture and stopped, because its window had been changed. The picture has its own window since then.
- Three places of one map look the same with the game's Direct3D renderer on CrossOver's own ddraw.dll. Light, textures and text agree. CrossOver's own Direct3D also shows parts of ceilings that walls should hide, and Glide hides them. Direct3D has more contrast there, probably because CrossOver's own version hands its colors to the display differently. No reference with real 3dfx hardware exists here.
- A picture took 14 to 18 milliseconds in the game's own counter on stock Wine and Schnitzel's engine, which fits its limit of about 60 a second.
- Without Glide the game falls back to [its own software renderer](logs/component/schnitzel-pfanne.log) in a window. That is neither WineD3D nor LegacyMetal.
- The owner played it from the Schnitzel app in a D3DMetal Pfanne.
- Sound was off in all of the project's runs. Not tried: long play, losing the foreground, other sizes than 640 by 480 and 800 by 600, and most maps.
- The game's player for recorded matches crashes with all three of its renderers, so it cannot help comparisons.

## Chicken Tournament

A free 3D game by Sascha Hlusiak from 2003, made with the DirectX 7 SDK. It is the first Direct3D 7 game. On December 23, 2026 it [started on LegacyMetal](logs/chicken/first-start.log) on CrossOver at the first try.

- It draws its landscape, trees, sky, radar, chickens and display in a window and in fullscreen at 1024x768. LegacyMetal logged nothing as unsupported.
- Its [calls](logs/chicken/calls.log) were listed on CrossOver's own ddraw.dll first and decided what to build.
- Fullscreen first stopped with an error, because the game takes its size from its window. That is fixed as described above.
- The landscape is different in every game, so pictures were compared with CrossOver's own by eye only and never of the same place.
- The game shows about 200 frames per second in a window and about 120 on CrossOver's own. That one was recording every call then, so the two numbers are not a comparison.
- It is version ct.zip from the [author's page](https://www.saschahlusiak.de/chicken-tournament/), SHA-256 db7e728167e694e6fea3fa9858f457ec2c4d076c25cc67225f0a976603eeb240.
- It [starts again with Direct3D 1 to 3 in the same file](logs/chicken/session-71.log), in a window and in fullscreen, up to the first seconds of play. Loading took 35 to 75 seconds this time, most of it at the step Music. CrossOver's own ddraw.dll waited there as well, in the one run made with it, in a window. Why it was faster before is not known.
- It plays in a window on [stock Wine 11.23](logs/early-games-stock.log) and [Schnitzel's engine](logs/early-games-schnitzel.log). Stock Wine shows 600 to 770 frames per second. Schnitzel's engine shows [2 to 50 with music and 744 to 1120 without](logs/early-present.log), so the music of that engine slows the game, not the drawing. CrossOver shows 480 to 930 without music, and loading the music takes it more than a minute.
- Not checked yet are longer play, the harvester and weapons, other resolutions, sound and losing the foreground.

## Monster Truck Madness trial

The first game that draws with execute buffers, from 1996 and made for DirectX 2. On December 23, 2026 its trial [raced in fullscreen with Direct3D on LegacyMetal](logs/monster/first-start.log) on CrossOver. No change to its drawing was needed. CrossOver's own ddraw.dll stops at the same place with "Unable to switch to full screen mode", also in a virtual desktop.

- It uses three instructions: render states, vertices that are copied unchanged, and triangles. Branches, matrices, light and texture loads in execute buffers still have only the probe.
- Checked are the menus, the start of a circuit race, driving, five camera views, the map and the direction finder, at 640x480. LegacyMetal logged nothing as unsupported. The game draws without a depth buffer, although its settings ask for one. Why is not known.
- Direct3D starts only after the dialog under Options, Graphics was confirmed with OK, in every start. Without that the race stays in a window and the game draws by itself, on both versions.
- Smoke is solid with a dark edge. The game's own renderer draws it see-through. With Direct3D the game asks for a texture whose pixels are either solid or clear, blended with ONE and INVSRCALPHA, so this follows from its request as far as we can tell. No working version was there to compare with.
- The menu bar of its window stays visible above the picture. Whether it did on Windows is not checked.
- Reported as Windows 98, the game ends with a privileged instruction. It runs with the bottle's Windows 10.
- It races the same way on [stock Wine 11.23](logs/early-games-stock.log) and [Schnitzel's engine](logs/early-games-schnitzel.log), seen at the start, while driving and from behind.
- Not checked yet are a whole race, sound, other tracks and losing the foreground.
- With LEGACYMETAL_TRACE=1 every new kind of instruction is written to the log once.
- The trial is mtmtrial.zip from [archive.org](https://archive.org/details/MonsterTruckMadness_1020), SHA-256 0e4ab2d49a3849f66a496b96e47aff9287407f605e6aabb3e444aebf8e0788b1. The owner accepted its license, which forbids taking the program apart. The files were unpacked without its installer, and only its settings file was changed.

## Tomb Raider II demo

The first game on Direct3D 1 to 3, from 1997 and made for DirectX 5. On December 23, 2026 it [started on LegacyMetal](logs/tomb2/first-start.log) on CrossOver at the first try. No change to LegacyMetal was needed.

- It uses Direct3D 2 and draws everything as single batches of finished vertices, about 180 in a picture. Its [calls](logs/tomb2/calls.log) hold no execute buffer.
- Checked are its settings dialog, the title, the start of the level, walking, a jump, shots, the inventory, and switching the depth buffer and the smoothing of textures with F7 and F8. All in a window of 512x384, and the title, level start and inventory also in fullscreen at 640x480. LegacyMetal logged nothing as unsupported.
- The level starts at the same spot every time. After the known difference in color handling, 0.6 percent of the pixels differ from CrossOver's own by more than 16 of 255, mostly on Lara, who breathes. The other scenes were compared by eye only.
- Its 256-color mode shows the title in fullscreen. In a window the game refuses it with WrongBitDepth. That was not tried on CrossOver's own.
- On [stock Wine 11.23](logs/early-games-stock.log) and [Schnitzel's engine](logs/early-games-schnitzel.log) the title, the start of the level, a jump and shots look the same as on CrossOver, by eye and in a window only.
- Not checked yet are the rest of the level, water, enemies, sound, losing the foreground and other resolutions.
- The demo is Tomb2.zip from [archive.org](https://archive.org/details/TOMBRAI2), SHA-256 db20f6e76bf8c235a61f59edf958c4c5ac3865989b533978d0884f5cbfeff31e. No license for the game was found in it. The files were unpacked without its installer, the game was not changed, and Microsoft's DirectX files in it were not used. The game expects the files in a folder named tomb2 on a CD drive.

## Unreal Tournament 2003 demo

The first Direct3D 8 game. Version 2206 [started on LegacyMetal](logs/ut2003/start.log) on CrossOver at the first try on December 22, 2026. No change to LegacyMetal was needed.

- It runs in a throwaway bottle without network. Its renderer imports Direct3DCreate8 from d3d8.dll. The project's d3d8.dll lies beside the program.
- Checked are the menu, a camera flight, playing and firing in DM-Antalus and CTF-Citadel in a window of 1024x768, and a match of twelve bots in fullscreen at 800x600. LegacyMetal logged nothing as unsupported.
- It uses the old pipeline for vertices, and both the old one and shaders for pixels, with up to four textures at once.
- Two maps were compared with CrossOver's own Direct3D 8 [from the same spot](logs/ut2003/pictures.log). After the known difference in color handling, 0.7 to 2.9 percent of the pixels differ by more than 16 of 255. In the difference pictures that were looked at, these are the swaying weapon, the breathing player, water and an icon of the display that changes.
- The old depth bias is used with 5 steps for the player's shadow and the glow of a shot on the floor. Both look the same as on CrossOver, whose steps are much smaller. Here the larger step did no harm. No lasting mark of a shot was seen on either, so marks on walls are still open.
- Stock Wine 11.23 and Schnitzel's engine start it as well, stock Wine in two of two starts and Schnitzel's engine in its only one. In CTF-Citadel [their pictures match those on CrossOver](logs/ut2003/engines.log), with 97 percent of the pixels identical once the player stands still. The rest is the breathing player, its shadow, the ammunition count and an icon.
- This comparison showed a fault on stock Wine. LegacyMetal adds its own view there, and macOS smoothed the picture when a Retina display enlarged it. Pixels stay sharp now, as on the other engines. All games on stock Wine looked slightly blurred before.
- Speed: in the demo's own benchmark LegacyMetal [averages 55 and 61 frames per second](logs/ut2003/speed.log) and CrossOver's own Direct3D 8 averages 44 and 43, over the same frames.
- The demo is from [archive.org](https://archive.org/details/unreal-tournament-2003-windows-demo-v-2206), SHA-1 of the archive 6d0b03f460ba6e95f394f76e1e07301473d9d349. The owner accepted its license, which forbids taking the program apart or changing it.
- The files were unpacked and copied without running the installer.
- Not checked yet are the other maps, the highest settings, sound, losing the foreground, long play, and speed or fullscreen on the other two engines. DM-Asbestos was still loading when its run ended.

## Halo: Combat Evolved

The first real Direct3D 9 game. On December 22, 2026 it started on CrossOver with LegacyMetal at the first try, in a window of 800x600. The owner played into the first mission and reported that it works pretty well.

- The menu, the level and the display in the game were drawn by LegacyMetal. The process had only the project's d3d9.dll loaded. Wine's wined3d was loaded as well. Halo also names DirectDraw, which would explain it.
- One [call was unsupported](logs/halo/first-start.log), SetSoftwareVertexProcessing. It is supported now, and later runs logged nothing as unsupported.
- The owner missed the muzzle flash of the assault rifle. Halo's own video settings hid it. The profile had specular, shadows and decals off and particles low. With them on and particles high, the [flash and bullet holes appear](logs/halo/muzzle-flash.log) on LegacyMetal and look like those on CrossOver's own Direct3D. The first comparison ran with the low settings and showed no flash on either.
- Halo starts with these low settings by itself. It [writes the same ones](logs/halo/default-settings.log) on CrossOver's own Direct3D, with a GeForce or Radeon of its time reported, with a faster processor in the registry, with lower requirements in its config.txt and after a clean exit. So nothing points at LegacyMetal. Either they are fixed or they depend on something not varied here. Real Windows was not available. Players have to raise them in the video settings.
- The same pictures showed that glows were missing. Halo asks for occlusion queries before it draws them, and LegacyMetal refused. With them the glow of a plasma weapon on the floor covers 231 pixels, before 39, and 242 with CrossOver's own Direct3D.
- Alien blood was reported missing too. Halo's blood splats are decals, which were off. The owner turned them on and sees the blood now. It was not compared with another Direct3D 9.
- Not checked yet are the exact pictures, other scenes against another Direct3D 9, other missions, and long play.
- Speed: Halo's own benchmark [averages 49 to 52 frames per second](logs/halo/speed.log) in three runs on LegacyMetal and 38 in one undisturbed run on CrossOver's own Direct3D, at 800x600 without vsync. LegacyMetal's Metal side took 4 of about 92 seconds, and shaders almost nothing. A later run with timers [measured the Windows side](logs/halo/windows-side.log). Its own work took 0.53 to 0.95 seconds for 53 million calls, and all of LegacyMetal 5 to 6 percent of the time. Without it Halo would reach about 54 frames per second at most. The rest is Halo, Wine and Rosetta, which were not told apart. Ten frames that take 3.4 seconds together are equally slow on both. The first run had 6 seconds of them, perhaps because macOS had not kept the shaders yet.
- With the known card name and the counted memory of session 64, Halo [averages 51.7 frames per second](logs/halo/known-card.log) and 37.6 on CrossOver's own Direct3D, one run each. A checkpoint and pictures from the benchmark look the same on both. They were compared by eye, and the benchmark ran without particles.
- Fullscreen at 800x600 [works](logs/halo/fullscreen.log). The picture keeps its shape between black bars. When another Windows program takes the foreground Halo minimizes, and afterwards it returns with the right picture and takes shots again. It also quits normally. With CrossOver's own Direct3D Halo cannot start this mode on the built-in display. The owner switched away and back with Command-Tab several times, and it works. Other sizes and the speed in fullscreen are untested.
- After switching back, Halo's own menu cursor and the pointer of macOS can be apart. This is [the same on CrossOver's own Direct3D](logs/halo/pointer.log). Halo draws its cursor itself and names DirectInput for the mouse, so it most likely adds up movements and misses those made elsewhere. The owner also sees the pointer of macOS over the game. That was not reproduced, since Windows reports the pointer as hidden.
- [Schnitzel's engine](logs/halo/engines.log) runs it with LegacyMetal at every start so far, with the saved game, glows, muzzle flash and the rest of that scene.
- Stock Wine 11.23 and the stable 11.0 show the same scene correctly with LegacyMetal, but many starts of Halo fail there before anything is drawn. Starts that reached the window were 2 of 19 with LegacyMetal and 2 of 5 with Wine's own Direct3D on 11.23, and 4 of 6 and 1 of 5 on 11.0. So LegacyMetal is not the cause. The logs point to Wine's own handling of exceptions. Schnitzel's engine, also based on 11.0, started 6 of 6 times.
- Wine 11.0 is wine-stable-11.0_1-macos-x64.tar.xz from [Gcenx](https://github.com/Gcenx/macOS_Wine_builds/releases/tag/11.0_1), SHA-256 b50dc50ec7f41d58b115a6b685d4d1315ba3c797bd3aa0f49213f2703cb82388. The DirectDraw and Direct3D 9 suites pass on it, hidden and visible.
- The retail disc uses SafeDisc, which is not worked around here. The official patch 1.0.10 is needed. Bungie's download is gone. The copy on archive.org has a valid signature of Bungie Inc. from May 2014 and SHA-256 88979f960a2c4e37218c2b1f3ed9a25773d7da487459fc1956a7142689d1d5a7.
- The installer needs mfc42.dll from Microsoft's Visual C++ 6 runtime in the bottle.
- The owner has to enter the product key and accept the license.

## TrackMania Nations Forever

Version 2.11.16, the free Steam edition, copied from the owner's Schnitzel Pfanne into a throwaway bottle without network. On December 22, 2026 it [started on LegacyMetal](logs/trackmania/first-start.log) on CrossOver at the first try.

- It goes from a window of 640x480 to fullscreen at 1470x956 and shows its menu with a lit globe, text and transparent buttons. LegacyMetal logged nothing as unsupported.
- Up to the menu, 8 of 12 kinds of draws use the old pipeline for both vertices and pixels, among them lighting and three textures at once. That is with the settings the game chose itself.
- It asks for queries of types 4 and 13 to 18, which are optional and refused.
- Its first dialog checks the network. "Ok" goes on, "Cancel" quits the game.
- A solo race on track A01 [draws and drives](logs/trackmania/race.log). Nothing is logged as unsupported except those queries. Of 48 kinds of draws, 21 use the old pipeline on both sides and 11 on one.
- The pictures were compared with CrossOver's own Direct3D 9. All differences came from [what LegacyMetal reports](logs/trackmania/pictures.log), not from how it draws. The game leaves out effects without a message.

| Seen on LegacyMetal | Reason | Now |
| --- | --- | --- |
| Panels were flat and not blurred | Copies out of textures worked but were not reported | Reported, with four other abilities that already worked |
| No clouds, plain tires, simpler car paint | The game looks the card up in a list, and LegacyMetal named itself | It names a GeForce 8800 GTX, as Wine does. Its DeviceIdentifier still tells it apart |
| Blurry textures and digits | Free memory was always 512 MB | Counted from 4095 MB down, as in Wine |
| Orange reflections on metal | Blending was denied for formats that are only read | Allowed, except for the four formats that Wine denies |

- The final build was compared in a fresh run of both. Menu, start line and metal look the same, and a metal mast has the same color, 3c3b39.
- With a yes for those four formats as well, the game picks an even higher level, which it does not use on CrossOver. The road then has a white glare. That is the game's own effect. CrossOver's Direct3D 9 [draws the same](logs/trackmania/glare.log) when a DLL in between gives the game the same answers. LegacyMetal keeps saying no, as Wine does. What a real GeForce of that time answers is a question for the comparison with Windows.
- Colors are less saturated than on CrossOver, by design. LegacyMetal shows them as sRGB, and CrossOver hands them to the display unchanged. Converting CrossOver's grass color gives ours within a few steps.
- White specks on the corners of panels and the jagged edge of the globe are the same on CrossOver.
- New formats: Q16W16V16U16, L6V5U5 and X8L8V8U8. They were found missing on the way and are not the reason for any difference above.
- Speed in [low power mode](logs/trackmania/speed.log): 10 to 15 frames per second in the race, and 8 to 14 on CrossOver's own Direct3D. About 93 percent of the time is spent in the game's own code. LegacyMetal takes about 4 percent, before 14. The game asks for about 120 pixel counts in each picture, and each one used to split the work. This did not raise the frame rate measurably.
- With low power mode off it was not faster: 8 to 14 frames per second, and 10 to 13 on CrossOver's own Direct3D. The battery was at 8 percent and charging, and the Mac had just restarted, so this needs a repeat.
- Schnitzel's fix for its sound, OpenAL Soft, is in the test copy.
- It also [runs on Schnitzel's engine](logs/d3d9/exit.log) with the right picture. On stock Wine 11.23 its textures are wrong, with Wine's own Direct3D 9 too, and it does not start every time.
- Not checked yet are other tracks and quality settings, sound and leaving fullscreen.
