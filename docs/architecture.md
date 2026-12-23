# First frame

The Windows control uses DirectDrawCreate from Wine. The separate Metal mode loads legacymetal.dll and never calls DirectDraw. Its exported stdcall function obtains the Unix function table with NtQueryVirtualMemory class 1000 and calls the ntdll dispatcher. A Wine builtin signature at DOS stub offset 64 and architecture-specific placeholder files allow discovery through the temporary bottle's DllPath. This is a private Wine ABI. The MinGW stub layout and CrossOver version are assumptions to recheck on upgrades.

The x86_64 Mach-O library exposes both Wine tables. One synchronous request includes a version, byte count, operation, 32-bit window ID, dimensions, nonce, reply and inline opaque BGRA pixels. The two layouts have identical size and contain no embedded pointers. The native check rejects a bad version and checks all 64 clear pixels. The PE caller checks the complemented nonce.

The host resolves the private macdrv_functions table from the loaded driver, acquires the HWND's client view, attaches a Metal view, releases the window data and later detaches before DestroyWindow. macdrv handles view creation. The probe issues all requests on one Windows UI thread and owns a single view. The host expands the pattern on CPU, blits through Metal to a readable CAMetalLayer drawable and copies it back in the same command buffer. It waits for completion and a positive presentation timestamp, then compares every texel against independent band boundaries. This verifies the drawable before composition. Occlusion, Retina backing scale, main-thread behavior across drivers and final on-screen compositing still need checks. Per-frame blocking and full readback are diagnostic only.

## Reuse decision

See [pinned sources](references.md).

- mtld3d separates a native or builtin D3D9 PE from a builtin shim and Rust Unix library. The same dispatch table serves WoW64. It uses macdrv client views and supports bottle-local placeholders. Adopt the deployment approach. Its pure Rust DXSO parser and MSL emitters merit separate shader fixture tests in stage 2. Leave the D3D9-specific state and host out of this core. A source baseline lacked winebuild and rustup. No third-party runtime was installed.
- DXMT pairs Windows winemetal thunks with a 64-bit Unix library for both PE architectures. It exposes separate WoW64 entries and resolves macdrv through a table or individual symbols. Its runner layout and D3D10/11 resources stay independent.
- Mullion extends that design with generated 32-bit thunks and additional architectures. Its installer stages runner libraries and prefix DLLs. Avoid replacing shared components or taking on its D3D10–12 shader stack.
- The project depends on none of these renderers. Only CrossOver's table layout was exercised. Before trying another driver, confirm its exported table and view ownership. Do not assume compatibility from a matching symbol alone.

## Stage 1 frame path

The game loads the ordinary PE ddraw.dll locally with a native-only override. IDirectDraw, IDirectDraw2, IDirectDrawSurface and IDirectDrawClipper use the public SDK vtables. QueryInterface exposes both device views on one allocation. They share the original IUnknown, reference count, cooperative level and display mode. Both create version 1 surfaces. The five-argument SetDisplayMode accepts the default or current refresh rate and zero flags. GetAvailableVidMem reports the same zero video heap as GetCaps because the surfaces use system memory. Reference counts are atomic. A surface holds its parent, and the primary retains its clipper. This first implementation assumes one submitting thread, one primary, one window and a trusted in-process caller. Concurrent devices and mixed diagnostic and application streams are unsupported.

DuplicateSurface gives a plain offscreen surface a second COM identity. The objects have independent descriptors, color keys and attachment slots. They share one reference-counted allocation for frame storage, its upload stamp, lock or DC ownership and the GDI mapping. Copies detect overlap by storage identity. Flip chains rotate entire storage pointers and cannot be duplicated.

Each device tracks live surfaces without holding an extra COM reference. EnumSurfaces snapshots the selected interfaces before entering application code and omits the desktop primary's private GDI staging surface. The callback owns each delivered reference. Cancellation releases the undispatched references. The temporary array is allocated only on enumeration.

The PE owns X8R8G8B8 system-memory rows. Lock exposes storage immediately after a 108-byte version 5 header. Offscreen Unlock stays local. A full-client Blt updates dimensions in place and makes one synchronous host call. The header carries fixed-width fields including a 32-bit window handle, total length, offset and pitch. Both sides check dimensions and layout. A host copy captures source pixels before the application can lock and change them again. No PE pointer persists in Metal work.

The host caches specialized Metal pipelines and rotates through three shared upload buffers. Before overwriting a slot it checks completion of the previous command. A full-screen triangle samples integer source coordinates using nearest-neighbor scaling and forces opaque alpha. Normal full-client submission uses framebuffer-only drawables and returns after commit. Detach drains outstanding commands. Verification mode uses a readable drawable, waits for a presentation timestamp and checks every pixel against the submitted rows. Stage 0 retains its separate v1 CPU expansion and independent expected pattern.

### Runner boundaries

- bridge/pe.c owns discovery of the Wine Unix dispatcher, with one-time initialization per module. The table still uses index zero. bridge/macdrv.h owns the private x86_64 view layout and lifetime. The host builds for both architectures from the same sources with `make hosts`. The CrossOver harness checks the Intel runner binary and stages only the Intel host.
- The arm64 artifact is a compile check. Its window adapter fails closed pending ABI inspection on an actual native Wine runner. Confirm module discovery, guest call ABI, both dispatch tables, client view and teardown independently for each translator and guest architecture. Run the v1 probe before the current Stage 1 probe. FEX and CrossArch selection belongs to the runner.
- Keep the x86 and ordinary x64 DLLs. Consider ARM64EC for x64 only after compatible runner and toolchain tests and matched profiles show appreciable frontend cost. Current timings do not isolate CPU translation overhead.

### Offscreen stretch and clipping

The CPU owns system-memory surfaces. Unclipped copies of equal size retain the row-copy path. Stretching uses a truncated 16.16 increment per axis, matching the observed CrossOver control on the tested ratios. For each destination clip rectangle the code rounds its source footprint outward and recomputes the increment. Source and destination keys are applied to individual samples. The presentation shader remains unchanged.

A scaled or clipped self-copy snapshots the overlapping operation's source rectangle once, before any visible region writes. Explicit clip lists are copied at SetClipList and must contain sorted, non-overlapping horizontal bands. Up to eight returned rectangles fit inline.

### Partial primary updates

Version 3 adds source and destination boxes to the Stage 1 frame header. Build the project DLLs and host together. The Stage 0 v1 request and dispatch index are unchanged.

The PE intersects screen-space destinations with the window client, maps the clipped interval back to the source and sends client-relative coordinates. Empty rectangles fail. Fully clipped valid draws succeed without a submission. The Metal host packs only the selected source rows into an upload slot. A fill uploads one texel.

Full-client draws retain the last upload slot and dimensions. The first partial draw or primary read reconstructs that image in a private texture and extends the slot's lifetime through reconstruction. Further partial draws load the texture, apply a scissored update and blit the complete result into the drawable. This still incurs a full-size GPU copy per partial presentation. On resize the texture preserves the top-left intersection and clears newly exposed pixels to opaque black. A full replacement discards this texture.

Explicit read-only client locks copy the selected region into a shared buffer, wait for GPU completion and return tightly packed XRGB rows to the PE. Unlock releases those rows. Debug verification maintains a separate CPU reference image and compares every drawable pixel. Normal presentation skips that diagnostic work.

### Indexed offscreen surfaces

The format word uses zero for XRGB32 and one for 8-bit indices. Indexed rows have DWORD-aligned pitch and a trailing 256-entry palette in red, green, blue, flags order. Both architectures use the same inline layout. Indexed reads from the primary are unsupported.

The surface holds a reference to its palette. Offscreen fills, keyed copies and stretching operate on indices. At each visible primary Blt the PE copies the current palette into the frame. The host packs visible indices into an upload slot, omitting row padding. It binds the 1,024-byte table as inline fragment data and saves a separate snapshot for deferred primary reads. A dedicated Metal fragment shader looks up the sampled index and outputs opaque RGB. XRGB32 draws keep their own shader. Capturing both arrays together lets a later primary read reconstruct the original colors even after SetEntries.

### Packed RGB offscreen surfaces

Frame formats 2 and 3 carry X1R5G5B5 and R5G6B5 respectively. DirectDraw describes both with a 16-bit storage size. Each row rounds up to four pixels. Locks, fills, source keys and same-format copies use the original words. An offscreen copy to XRGB32 can expand packed pixels or look up a palette after checking the original source key. Other mixed offscreen layouts return DDERR_UNSUPPORTED.

The Metal upload omits row padding and keeps two bytes per pixel. Each format has a separate fragment function. The shader ignores the unused RGB555 high bit, normalizes channels by 31 or 63 and writes opaque color to the BGRA8 target. The verification path independently rounds with integer arithmetic. The host caches pipelines on first use and releases them at detach.

### Three-byte BGR rows

Frame format 4 carries blue, green and red bytes in that order. The PE rounds each BGR24 row up to eight bytes. Stretch and overlapping copies advance by the actual byte pitch because a padded row can contain a fractional number of three-byte pixels. The host packs only the visible bytes and the Metal fragment function loads exactly three bytes per sample.

### Writable primary client locks

A primary surface reuses one staging allocation sized for the largest client lock so far. Read-only and read-modify-write locks fetch the selected XRGB pixels. Write-only locks skip readback and require the caller to supply the entire rectangle. Unlock submits the writable region before the caller can reuse the buffer. It preserves the client-relative origin and clips against the current client if the window shrank. Read-only unlocks submit nothing.

### XRGB32 offscreen GDI access

On the first GetDC the PE moves the frame into a page-file-backed section. A top-down 32-bit DIB maps the same section at the pixel offset, leaving the frame header outside the bitmap. Subsequent GetDC calls select the cached bitmap into a fresh memory DC. ReleaseDC flushes GDI writes and deletes the DC. No per-call pixel copy is required. The application can draw into its surface using GDI, while DirectDraw still presents through Metal.

### Windowed color keys

Version 4 appends source and destination key flags and inclusive ranges. Each keyed Blt uses a partial update even when it covers the client, preserving previous colors for rejected pixels. Metal compares the source in its native representation before conversion and fetches the existing attachment color for destination tests. Function constants specialize pipelines by format and enabled keys. Unkeyed shaders omit the destination input. Stage 0 retains its original request layout.

### Offscreen flip chains

A double or triple buffer chain has a ring of stable surface interfaces. Each GetAttachedSurface or enumeration callback transfers a reference to the next member. One aggregate count keeps the ring alive while any member has an external reference. Normal Flip rotates frame pointers and associated DIB resources. A targeted flip exchanges only the selected buffer and the front. Both operations reject an active lock or DC on any member. A windowed application presents the new front with an explicit Blt to the primary. Flip itself issues no Metal call.

### Display queries

GetDisplayMode and GetMonitorFrequency query the runner with EnumDisplaySettingsW. EnumDisplayModes snapshots its filter and deduplicates width, height, format and requested refresh rate. It stops immediately when the caller cancels. The mode list describes the runner. Changing display modes remains unsupported.

### Window clip queries

The standalone DirectDrawCreateClipper export and the device method share the same implementation. GetClipList requests a screen-space system region from the runner for each window query, intersects an optional filter and returns the exact RGNDATA byte count. This does not change the Metal presentation path.

### Capability queries

GetCaps validates both destinations before writing. The DX3, DX5, DX6 and DX7 layouts receive only their declared byte counts. The two reports describe the same tested implementation. There is no separate video-memory allocator, FourCC codec, overlay or Direct3D support. Offscreen Blt completes its CPU work before returning. Primary submission status and lost-surface restoration remain open.

### Full-client upload reuse

Version 5 adds a 64-bit content identifier as two 32-bit words. The PE clears it before any writable offscreen lock, copy or fill and on ReleaseDC. Flip rotates the stamp with the storage. The first full presentation after a write assigns a new identifier. A zero stamp prevents reuse.

The Metal host reuses only the preceding full upload with identical content, source dimensions and format. Palette edits only replace the inline table, so an unchanged index buffer can be reused. A reused upload remains immutable. The same serial command queue reads it again, and its latest command protects the slot from overwrite. A synchronous primary read saves a private texture while keeping the last full upload eligible for reuse. If the client resizes, the saved texture takes precedence when reconstructing the client so exposed pixels stay black. Partial updates end full-upload reuse. Source writes through any duplicate share one stamp and one written region.

### Bounded source uploads

Version 6 adds a base identifier and a dirty box to the frame. When stamped content is written, the PE moves the current stamp to the base and records the locked, filled or copied rectangle. Later writes grow one bounding box until the next stamp. GDI writes have no known extent, so they clear the base and the whole source uploads again. The region lives in shared storage, which covers duplicates and follows a flip.

If the base matches the retained upload in dimensions and format, the host copies one contiguous run of packed bytes, from the first changed pixel to the last, into the next upload slot. A blit in the same command buffer applies it to the retained buffer before the draw. The CPU never writes to a buffer that is in flight. Copies round outward to four bytes as macOS requires. A tall, narrow or widely separated edit therefore also uploads the unchanged pixels between its rows.

Any mismatch uploads the full source. That covers another source, an intervening partial client draw, a primary reset and a version that never reached the host. The host forgets the retained identifier while a bounded update is outstanding and restores it on success, so a failed submission cannot serve as a base.

The box relies on the DirectDraw rule that callers write only inside the rectangle they locked. A game that breaks it could show stale pixels until the next full upload. No game has been tested for this.

### Indexed and packed GDI access

Each indexed DC acquisition reads the current attached palette into the DIB color table. RGB555 and RGB565 DIBs use explicit bitfields. The bitmap shares frame storage whenever the DWORD-aligned DIB pitch matches the DirectDraw pitch. Otherwise GetDC and ReleaseDC copy only the active bytes of each row to and from a cached DIB. Flip rotates that bitmap alongside the pixel storage.

### Primary client GDI bridge

For a windowed primary with an HWND clipper, GetDC reads the retained client into a cached XRGB32 offscreen surface. It sets the DC origin so the application uses primary screen coordinates. ReleaseDC flushes the bitmap and submits the client through the same Metal path as writable locks. Each acquisition incurs a full-client readback and each release sends the full region. The backing bitmap is replaced on client size changes.

### Logical display modes

A DirectDraw 1 object can reserve the process-local exclusive slot and select a logical 8-, 16-, 24- or 32-bit mode. SetDisplayMode changes the surface layout seen by that object and the default layout of new offscreen surfaces. It leaves the OS mode and the application window bounds alone. Selecting a different mode or restoring the desktop marks an existing primary and its back buffers as lost. They keep their size and format. Restore returns DDERR_WRONGMODE until the program returns to their mode, so most programs release them and create a new primary. The change is refused while one of these surfaces is locked or has a DC.

A logical primary stores native pixels. Writes, DC release and flips submit that storage to Metal at the current client size. Palette entries belong to the logical front across flips. SetEntries on the attached palette triggers a redraw, deferred through an outstanding lock or DC. The desktop primary still uses the retained client texture and explicit window clipper. See the fullscreen placement section below.

IsClipListChanged records explicit list mutations until the next successful poll. For an HWND, polling compares the full system region with the last successful sample. Filtered GetClipList calls leave this state alone. Only games that poll window regions retain a GDI region for comparison.

DirectDrawEnumerateA/W and DirectDrawEnumerateExA/W expose one primary device with a null GUID. Extended callbacks receive a null monitor. Each call owns its writable strings and forwards the caller context. Callbacks can create a DirectDraw object without holding an enumeration lock.

### Primary replacement

The DirectDraw object keeps its bridge module and Metal view while the same HWND is in use. Releasing the primary sends the header-only LM_RESET_PRIMARY operation. It forgets the last upload, retained texture and verification pixels. The existing queue, pipelines and upload slots survive. In-flight slots still wait before reuse. Changing HWND or releasing the device drains and detaches. A failed reset falls back to detaching. The PE and host must come from matching builds.

### Logical primary activation

The logical primary tracks activation of the cooperative window on its owning Win32 thread. A chain shares its front buffer’s loss state. Once the window has been active, observing another active window latches loss. Ordinary system-memory surfaces skip the window query. After reactivation, Restore on the front requires all locks and DCs to be released. It presents the retained front and restores the chain together. A failed presentation leaves the chain lost. This polling design can miss a transition between calls.

### Fullscreen placement

With DDSCL_EXCLUSIVE and DDSCL_FULLSCREEN, selecting a logical mode places a visible, restored top-level Win32 window over its nearest monitor. DirectDraw saves its original bounds and frame styles, removes the border and extends the client to the desktop pixel dimensions reported by Wine. A hidden window defers placement until a visible primary update. The module preserves z-order and activation and never requests a physical display mode change.

RestoreDisplayMode, switching back to normal cooperation, replacing the cooperative window and final device teardown all request restoration. Only frame-related style bits are restored, leaving unrelated changes intact. The guard around Win32 frame changes rejects recursive mode changes and primary creation while the window procedure handles size messages. The Metal view and fixed-width bridge are unchanged.

### Cross-process activation probe

The parent locks the indexed back buffer for reading and starts a second copy of its own executable. Both Win32 message loops keep running. The parent checks the PID of the foreground window before querying the chain, then asks only the helper popup to close. The helper has an independent exit timer. A successful cycle requires a clean helper exit and the original game window back in the foreground. Restore must reject the inactive window, then the outstanding lock. Unlocking permits restoration and a subsequent flip.

The activation test uses the existing DirectDraw implementation. It exercises Win32 activation separately from drawable availability by selecting the private Metal test host. The full visible suite also requires these checks. A complete switch away and back between DirectDraw calls can still go unnoticed.

### Drawable size changes

After the Wine driver creates a view, the host flushes the AppKit thread's pending Core Animation transactions before acquiring the first drawable. A caller already on the main thread flushes directly. Other callers wait up to two seconds for a main queue block that holds only a semaphore. Failure closes the new view. This synchronization occurs once per attachment.

Stage 0 and DirectDraw use the same size check before requesting a drawable. When the requested size changes, the host sets the CAMetalLayer drawable size and flushes pending Core Animation transactions on the submitting thread. The steady-size path skips the flush. Verification still requires a positive presentation timestamp, completion within the existing callback deadline and exact pixel comparisons. Failure messages distinguish a callback timeout from a nonpositive timestamp and include the dimensions.

### Minimized exclusive windows

Only a logical primary and its implicit flip buffers track minimization. IsIconic takes precedence over activation because the minimized window can remain active. When the application calls DirectDraw during minimization, the front latches loss and sends one header-only LM_SUSPEND_VIEW request. A v5 host releases the Wine presentation view while retaining ownership of the HWND, the Metal queue, pipelines, uploaded pixels and verification history. Older hosts rejecting the request fall back to a full detach. The next publication attaches a fresh view.

A mode selected while minimized leaves the window alone. A primary created then starts lost. After the game reopens its window, Restore applies deferred fullscreen placement. If the front has already presented an image, Restore resubmits it. A new primary waits for the first application draw, avoiding an extra upload of blank pixels. A failed publication leaves the chain lost. There is no animation delay on the runtime path.

### First drawable after reattachment

When a suspended view reattaches on the tested Intel host, the main queue finds the NSView backing the Metal layer or one of its ancestors. On macOS 14 or later a temporary CADisplayLink signals the submitting thread on its second callback. This allows a full refresh interval even if a callback was already pending. The link is invalidated on completion or timeout. The two-second attachment deadline remains in place. Normal frame submission and fresh attachments skip this wait.

A caller on the AppKit thread cannot block its own run loop. That path, systems before macOS 14 and views without a suitable delegate retain the transaction flush alone. Immediate post-restore draws on those fallback paths remain unverified.

### Game startup calls

SetCooperativeLevel accepts hints that need no work here, including ALLOWMODEX and the FPU flags. MULTITHREADED is still rejected because the host assumes one submitting thread. Requests for video memory succeed. The surface lives in ordinary memory and reports the placement it was asked for, because some programs stop without it.

Vertical blank calls use a simulated scan position derived from the performance counter and the current refresh rate. Waits sleep until the last two milliseconds, then yield. This paces a game at the right rate but has no fixed phase to the real display.

A logical primary remembers which storage started at the front. GetGDISurface finds the surface holding it after flips, and FlipToGDISurface brings it back.

Rejected flags and descriptions at the main entry points print one line per call site with the value. Calls without an implementation were already logged this way.

### Pointer area in logical modes

The desktop keeps its resolution in a logical mode, so a game sees pointer positions outside the mode it requested. After each published frame, the foreground window's pointer is confined to the mode's rectangle at the client origin. A smaller region set by the game is left alone. Windows drops the limit on activation changes and the next frame restores it. Leaving the mode clears it. This suits games that draw their own cursor. A visible system cursor would not line up with the scaled picture, and a mode larger than the desktop cannot be fully reached.

### Picture shape in logical modes

Version 7 lets a full draw name a destination box. The host scales the whole source into the box and clears the rest of the client to black. A zero box still means the whole client, so windowed games are unaffected. The PE computes the largest centered box with the mode's shape. Pixels count as square except in 320×200 and 640×400, which filled a 4:3 monitor. Rebuild the PE and host together.

The pointer stays confined to the mode's area as before, so its mapping does not depend on the bars. Verification checks the bars as well as the picture. The logged first color is the first picture pixel.

### Display pacing

Version 8 marks frames that come from Flip. Those follow the display refresh. Locks, blits, fills and palette edits on a visible surface never waited for it on period hardware, so the host turns display sync off for them and a newer picture may replace one that was not shown yet. Verification keeps sync on because it needs a timestamp for every frame. Its passing runs therefore cover pixels, not this pacing. Games that want the refresh call WaitForVerticalBlank.

`tools/timing` holds a DLL that sits between a game and any DirectDraw implementation and logs the duration of each call. It is a test tool and is not part of the runtime.

### Skipping pictures the display cannot show

The host shows at most one direct write per display refresh. A full draw that arrives sooner is copied and kept, replacing any older one still waiting. A timer shows the last one if the game goes quiet, so a final picture is delayed by at most about one refresh. A lock serializes that timer with the submitting thread. Reads, partial draws, view suspension, primary resets and teardown first show the waiting picture, because they build on it. Flips and verification runs are never delayed, and a flip replaces a waiting picture.

A skipped picture can hold the base for a later bounded update. The host then uploads the full source, at most once per refresh. The refresh rate is read once from the main display, so a game on a second display with another rate is paced by the first.

### Self-contained builtin DLL

ddraw.dll asks Wine for a Unix library paired with its own module. That works when Wine loads it as a builtin from a searched folder. A native copy beside a game has no such pair, so it loads the separate builtin legacymetal.dll as before. Both paths run the same host library.

### DirectDraw 4 and 7

Each device and surface object contains one view per newer COM version. A view shares the object's reference count, converts descriptors and forwards to the version 1 methods, so all versions use the same storage and Metal path. A method accepts another surface only through its own interface version. DirectDrawCreateEx creates version 7 devices.

Flips with DDFLIP_NOVSYNC do not follow the refresh. Lock and blit flags that only describe intent or waiting are accepted, because copies finish before the call returns. MULTITHREADED is accepted because it concerns Direct3D calls. The runtime itself still expects one calling thread.

Mode tests and overlays are logged as unsupported. Texture priority and level of detail return DDERR_INVALIDOBJECT until textures exist. A surface with its own storage holds up to 16 locks on separate rectangles. Versions 1 to 3 release one by its pointer, versions 4 and 7 by its rectangle. A sole lock needs no name. A visible surface shows its changes once, after the last lock ends. Each lock on the desktop primary has its own staging buffer.

### Program memory

A surface can use pixels that the program allocated, with its own row spacing. The bridge needs its header and pixels in one block, so the surface keeps a frame as a working copy. Each use as a source, destination or DC first copies the program's rows in, and each successful change copies them back. A lock returns the program's own pointer. The program can write without telling DirectDraw, so every use uploads the whole surface. SetSurfaceDesc replaces the storage and never frees the program's memory.

### Raster operations and formats

Operations that ignore the pattern work bitwise on whole bytes in every format. The source is first scaled and converted into a temporary surface, which also handles overlap. Copies between RGB formats widen each channel to eight bits and then drop low bits, so a color returns unchanged to its own format.

### Mirrors and desktop locks

A mirrored blit first copies the source rectangle in mirrored order into a temporary surface with the same format, keys and palette. The normal path then uses it as the source. This costs one extra copy and keeps a single implementation of scaling, keys and presentation.

A lock on the windowed primary that is not contained in the client returns a separate buffer covering the requested area. The client part is read first and submitted on Unlock.

### Windows on stock Wine

CrossOver and Schnitzel's engine export macdrv_functions, a table that hands out a Metal view for an HWND. Stock Wine does not. When the table is missing, the host looks through the application's Cocoa windows for the one whose hwnd property matches, and adds its own view with a CAMetalLayer. The property is part of Wine's public source and is not a stable interface. Only top-level windows can be found this way.

The view passes mouse events through to Wine. Its layer enlarges with nearest-neighbor sampling, so a Retina display shows sharp pixels as on the other engines. It is aligned with the bottom of the content area, because Wine draws a menu bar above the client. All AppKit work runs on the main thread with a two second limit.

macOS did not show the first two pictures of a new layer in this setup. The host therefore shows black until one picture is confirmed on the display. The same can happen in any view after a pause in which the window changed. When half a second passes without a picture, the host first repeats the last one until it is confirmed. Later size changes wait for a display refresh. Runners with the table keep their previous path.

### Controls inside the picture

The Metal view covers everything Wine draws in the client. With WS_CLIPCHILDREN, DirectDraw must leave child windows alone. The PE computes the client area without its visible direct children and sends it as LM_SHAPE, new in bridge version 9, whenever it changes. The host sets a mask on the layer, so Wine's own drawing shows through. Pixels in the drawable stay complete. More than 256 parts, or an exclusive display mode, show the whole picture. Dialogs are separate macOS windows and need nothing.

### Early Direct3D

ddraw.dll contains the core of Direct3D 9, as d3d8.dll does. A DirectDraw object owns one device of the core with a hidden window of one pixel, made when the first Direct3D device or vertex buffer is created. Several Direct3D devices share it. Each keeps its states in a block while another one is active.

SurfacePixels holds the pixels of a surface and, once Direct3D uses it, a twin on the graphics card. A version number says whether the twin is up to date, and a flag says that the card has drawn since. Every path that reads or writes the memory calls arrive or pull first, which fetches the picture when needed. Draws send changed memory first. Flips exchange the whole storage, so the twin moves along.

A picture that covers the whole client goes to the display without being fetched. DirectDraw sends LM_PICTURE, new in bridge version 10, a frame without pixels that names the texture. The host lets the graphics card copy it into one of three buffers with the layout of an upload. From there on it is an ordinary frame, which can wait for the next refresh, stay as the retained picture, and lie under partial updates. Both sides use one Metal queue, so the order of draws, copies and presents is kept without waiting. Partial, keyed and mirrored copies to the display, and surfaces whose palette changed since the draw, still take the way through memory.

One lock, Hold in ddraw.cpp, guards the calls once a program asks for several threads or makes a device of Direct3D 1 to 3.

The desktop keeps its size in a logical mode. When a program sets a view that is larger than its target but fits its window, positions are taken as pixels of the window from then on, and the picture fills the window.
