# LegacyMetal implementation plan

## Handoff to the main coding chat

Build a direct Metal graphics runtime for Windows games from the DirectX 1–9 era and Windows 3dfx Glide games running through Wine or CrossOver on macOS. Follow the order of work below. Make working code and tests in small increments. Update this file as milestones pass. Session 1 built the stage 0 probe and verified direct Metal drawable presentation on CrossOver x86 and x64. See [session status](docs/status.md) and [compatibility logs](docs/compatibility.md). Session 2 verified the first project DirectDraw 1 windowed path on CrossOver x86 and x64. Session 3 added XRGB32 offscreen copies, rectangular locks, fills and unkeyed BltFast. Session 4 verified keyed XRGB32 offscreen sprites through Metal on CrossOver x86 and x64. Session 5 verified XRGB32 offscreen stretching, overlapping self-stretch and explicit clip lists. Session 6 verified partial windowed primary updates, fills, read-only client locks and resize preservation on CrossOver. Session 7 verified 8-bit indexed offscreen blits and palette changes without rewriting indices on CrossOver x86 and x64. Session 8 verified RGB555 and RGB565 offscreen operations and windowed Metal output on CrossOver x86 and x64. Session 9 verified BGR24 offscreen operations and windowed Metal output. Session 10 verified write-only and read-modify-write primary client locks. Session 11 verified GDI drawing into XRGB32 offscreen surfaces. Session 12 verified windowed source and destination color keys through bridge v4. Session 13 verified double and triple offscreen flip chains with a separate unattended Metal test host. Session 14 verified display mode queries and filtered enumeration. Session 15 verified standalone clippers and HWND region queries. Session 16 verified legacy capability report sizes and system-memory status calls. Session 17 verified keyed offscreen conversions to XRGB32. Session 18 verified reuse of unchanged full-client uploads in offscreen tests. Session 19 verified indexed and packed offscreen GDI access. Session 20 verified primary client GDI access. Session 21 verified virtual primary modes, flips and palette-only redraws offscreen. Session 22 verified palette-only Metal uploads. Session 24 verified explicit and hidden window clip change polling. Session 25 verified default adapter enumeration and visible bridge v5 presentation on both guest architectures. Session 26 verified windowed flips and visible logical mode transitions. Session 27 verified loss and restore between probe windows. Session 28 verified fullscreen flips and window restoration on CrossOver x86 and x64. Session 29 verified cross-process Win32 activation and restoration with private Metal targets. Session 30 verified visible cross-process recovery on both guests after synchronizing initial view attachment. Session 31 verified settled minimize and restore cycles on CrossOver x86 and x64. Session 32 verified the first fill after Restore without a probe delay on both guest architectures. Session 33 verified shared DirectDraw 1 and 2 device identity, cross-version blits and logical mode selection on x86 and x64. Session 34 added shared offscreen duplicates and enumeration of existing surfaces for both device versions. Session 35 added upload reuse after primary readback and probes for independent palettes on shared indexed pixels. Session 36 verified bounded uploads after small source edits through bridge v6. Session 37 added common startup calls and vertical blank timing. Stage 1 remains in progress. Update [progress.json](progress.json) each coding session and regenerate the README with `make progress check-progress`.

**Hard constraint** — Every supported graphics entry point must reach Metal directly through our own implementation. No runtime forwarding to a newer Direct3D version, DXGI, Vulkan, OpenGL, WineD3D, DXVK, MoltenVK, DXMT or D3DMetal for rendering. A Wine host bridge, shared internal state, shader compiler and Metal command encoder are necessary implementation details. They must never require another graphics API. CPU operations for surface access and exact legacy behavior are fine.

Leave the user's DXMT setup for D3D10/11 and D3DMetal 4 setup for D3D12 intact. Test in disposable prefixes and bottles. Scope is graphics. Wine continues to provide windowing, input, sound and other Windows services.

## Order of work

Real games decide what comes next. Sessions 1 to 36 built features from the API lists without running a game. From session 37 this order replaces the older sequencing notes.

1. **Run original StarCraft** in a disposable bottle, from the title screen into a map. Done with the 1.01 shareware demo in session 37. The full game remains untested.
2. **Fix what it hits.** Turn every failure into a small probe before fixing it. Pointer positions and the 4:3 picture shape are fixed. Screen writes no longer wait for the display. Sound, movies and longer play remain untested.
3. **Launch it through Schnitzel** with a disposable Pfanne and a reversible per-game install, since that is how this will ship. Done with its command line launcher in session 42. The app's [per-game option](docs/schnitzel.md#using-the-reported-integration) has since run StarCraft from the command line. The app window itself remains untested.
4. **Run a second DirectDraw game**. DirectDraw 4 and 7 and the matching surfaces pass the probes since session 43. Cave Story only uses DirectDraw 1. [FreakOut and Outpost](docs/compatibility.md#freakout-and-outpost) use DirectDraw 7 and run on all three engines.
5. **Decide on Direct3D 9 and 8 before Stage 2.** [mtld3d](docs/references.md#similar-projects) already covers both on Metal under a license that allows reuse, but only on ARM64 Wine. CrossOver 26.3 and Schnitzel's engine are x86_64. Compare porting or reusing it with writing our own. DirectDraw, early Direct3D and Glide have no direct Metal alternative that we found. This needs the owner's decision, because the hard constraint asks for our own implementation.
6. **Finish Stage 1 exit tests**, then continue with D3D9, D3D8, early Direct3D and Glide in the milestone order. Pick a game before starting each stage and implement what it calls first.

Optimize only when a profile of a running game shows a cost. That defers per-slot upload versions for flip chains. Native ARM64 Wine, FEX, CrossArch and ARM64EC wait until a supported runner needs them. Unused API corners stay listed as open and wait for a game or probe that needs them.

## First coding session

1. Inventory the host with sw_vers, uname -m, xcode-select -p and xcrun. Check Metal device availability, Wine builds and development files, CrossOver version, Windows cross-compilers and supported process architectures. Record exact versions and missing prerequisites in docs/environment.md. Start with Apple silicon and prioritize 32-bit Windows games under WoW64. Verify the actual host architecture in each process before selecting a bridge.
2. Time-box a review of [mtld3d](https://github.com/notmgn/mtld3d), [DXMT](https://github.com/3Shain/dxmt) and [Mullion](https://github.com/dttdrv/mullion). Compare PE DLL loading, host calls, WoW64 marshalling, window surfaces, deployment and licenses at pinned revisions. mtld3d already targets D3D9 directly and reports limited game testing. Run its baseline in isolation if practical. Decide whether its host code or compiler can be reused independently. Record the decision and evidence in docs/architecture.md. Keep D3D9 device semantics out of the shared core.
3. Create a standalone x86 Win32 probe in tests/windows/ddraw_flip using public headers. Load ddraw.dll, call DirectDrawCreate, set cooperative level, create a primary and offscreen surface, Lock, write an asymmetric four-color pattern using the reported pitch and masks, Unlock and Blt to the window with a clipper. Log DLL path, HRESULTs, format and pixel samples. Handle negative pitch and window coordinates. Run first with Wine's builtin in a control prefix. Add exclusive Flip as a separate test later.
4. Prove the host path before building out COM. Load a minimal project DLL from that probe, round-trip a versioned request, create a Metal device and queue, clear a texture and verify readback. Then present the pattern to the actual Wine HWND through a host-backed Metal drawable. Verify the window moves, resizes and closes cleanly. Run with Wine and CrossOver separately. An offscreen pass alone leaves presentation open.
5. Supply reproducible build, run and uninstall commands, a log and a failing test for the next gap. If one runtime is unavailable, continue on the other and mark the missing run untested. If neither runs, build the portable pixel tests and Windows probe, and validate the native Metal path independently. Never report an unrun check as passing.

## Architecture to prove

Default to C or C++ for Windows ABI shims and Objective-C++ for native Metal unless the reuse review favors a different core. Keep one build entry point. Use this proposed split as files become necessary.

| Directory | Responsibility |
| --- | --- |
| pe/ddraw | DirectDraw exports, COM identity, surfaces, clippers, palettes, early Direct3D discovery and shared surface ownership |
| pe/d3d8, pe/d3d9, pe/glide | API-specific exports, calling conventions, validation, state defaults, lifecycle and error mapping |
| bridge | Wine-compatible host calls, batched commands, transfer storage and handle lifetimes |
| core | Shared resource descriptions, draw state snapshots, format rules and scheduling |
| shaders | Fixed-function specialization and legacy shader bytecode decoding to Metal Shading Language |
| metal | Device, buffers, textures, pipelines, command encoding, display and optional MetalFX |
| tests, tools, docs | Probes, comparison runner, reversible packaging, compatibility matrix and provenance |

- Verify exports by name and ordinal, x86 stack cleanup, structure packing, COM vtable order, QueryInterface identity and reference counts against each SDK generation. Inventory additional module names such as d3dim and d3dim700 from real imports and activation tests. Add shims only where required.
- Prefer a supported Wine PE/Unix interface and Wine's macOS window integration. Prove access to the correct child or client view, drawable size and thread ownership on each runner. Document any build-specific private ABI dependency. Prefer a per-app install. If a runner requires host modules, use an isolated runner copy and a manifest of changes.
- Pass fixed-width fields, checked offsets and opaque handles across bitness boundaries. Marshal pointer-bearing inputs explicitly. Copy transient draw data before return. Batch draws and flush at observable boundaries. Track submission serials so GPU work finishes before storage is recycled.
- Give each surface one authoritative content version. Track CPU and GPU writes, dirty rectangles, lock modes, staging copies and readback waits. Preserve legacy packed formats and palette indices when Metal lacks a matching format. Share backing storage across DirectDraw and early D3D views.
- Generate MSL directly from validated tokens or fixed-function state. Cache pipelines by relevant state, attachment formats, sample count and shader identity. Keep ordinary constants dynamic. Test pixel centers, depth range, viewport orientation, winding, fog, alpha test, sRGB and precision per API. Avoid a universal half-pixel correction.
- Build 32-bit code with SSE2 math and stack realignment, because Rosetta runs x87 in software. SSE math ignores the x87 precision that games and early Direct3D set. Decide what each API does with the FPU control word, including D3DCREATE_FPU_PRESERVE, and test it. Profile a slow game before blaming the graphics, since its own x87 code stays slow.
- Expose only capabilities backed by tests. Return the appropriate API error for unsupported operations and log the first occurrence with enough state to reproduce it. Keep game-specific workarounds isolated, documented and switchable.

## CPU architectures and the Wine bridge

Continue Stage 1 with the next x86 DirectDraw test in [session status](docs/status.md). Keep the existing Stage 0 probe as a regression test. ARM64 work can proceed independently of DirectDraw. Prioritize 32-bit x86 games, then x64. Native Windows ARM64 games are outside the current target.

CPU translation is the runner's responsibility. LegacyMetal translates graphics calls. The paths below show call flow. All builds share one Metal backend source tree, compiled for the host process architecture.

### Current path — Rosetta-based CrossOver

    x86 game → x86 PE DLL → WoW64 dispatch ─┐
    x64 game → x64 PE DLL → x64 dispatch ───┴→ x86_64 Mach-O host → Metal → Apple GPU

On Apple silicon, Rosetta runs the Intel host code. [Stage 0](docs/compatibility.md) verified both diagnostic paths on CrossOver 26.3 using legacymetal.dll. Game-local DirectDraw probes now pass on both paths. Real game testing remains open. Preserve the [working bridge](docs/architecture.md) and isolate its private Wine loader and macdrv assumptions behind small adapters.

### Target path — native ARM64 Wine or CrossOver

    x86 or x64 game → matching PE DLL → runner dispatch → arm64 Mach-O host → Metal → Apple GPU

Use the runner's CPU translator for Intel code. Test [CodeWeavers' FEX path](https://www.codeweavers.com/blog/mjohnson/2026/7/31/crossover-preview-the-right-to-bear-arm64-on-mac) and CrossArch where offered. Confirm guest bitness support separately for each runner and translator. Never select a CPU translator by DirectX version.

- Keep Windows ABI handling in the frontend. Use versioned fixed-width messages, explicit lengths, offsets and opaque handles. Test layout and alignment on each build. Batch work where API ordering permits. Keep shader compilation, resource management and Metal encoding on the host.
- Select the host binary by runner process architecture, not Mac model. Verify module discovery, dispatch tables, calling conventions and window access on ARM64 before assuming compatibility. Run Stage 0 for each available combination, then repeat the x86 DirectDraw probe. Record runner, translator, guest and host architectures, pixels and teardown results. Mark unavailable combinations untested.

### Optional experiment — ARM64EC frontend for x64 games

    Emulated x64 game → native ARM64EC PE DLL → runner dispatch → arm64 Mach-O host → Metal

[ARM64EC](https://learn.microsoft.com/en-us/windows/arm/arm64ec) allows x64 and native code to interoperate in a compatible process. It does not replace the 32-bit frontend. First prove the runner and toolchain support DLL loading, exports, COM vtable calls, callbacks and host dispatch. Keep the ordinary x64 DLL as fallback.

Only pursue this if profiling shows meaningful frontend overhead. Compare identical x64 workloads with each frontend on the same ARM64 runner and translator. Measure CPU time, bridge calls per frame, median and p99 frame time, and pixel parity. Include frequent small calls to expose transition costs. Ship only with reproducible gains and passing compatibility tests.

## Milestones and exit tests

Track each row independently on stock Wine, CrossOver and Schnitzel's own Wine engine. Stage 0 passed on CrossOver, on Schnitzel's engine and on stock Wine 11.23. Stage 1 has a verified CrossOver windowed subset. Stages 2–7 are pending. The order prioritizes shared presentation and a programmable path early.

| Stage | Implement | Evidence required to advance |
| --- | --- | --- |
| 0. Host | First-session bridge and window test | x86 probe presents the expected pattern on Metal. Repeat with x64 where applicable. Record any runner disparity. |
| 1. DirectDraw | IDirectDraw 1/2/4/7 and surface revisions 1/2/3/4/7, Lock, Blt/BltFast, fills, stretch, clipping, color keys, 8-bit palettes, 15/16/24/32-bit pixels, flip chains, mode changes, loss/restore, GetDC/ReleaseDC and GDI interop | Palette animation without rewriting pixels, overlapping copies, keyed sprites, windowed and fullscreen flips, focus loss and restoration. Check pixels and HRESULTs. Run a 2D game. |
| 2. D3D9 and 9Ex | d3d9.dll, adapters, caps, swap chains, pools, reset/loss, buffers, textures, FVF, declarations, fixed function, shader models 1–3, render targets, depth, queries, state blocks, multisampling and Ex lifecycle | Start with a textured triangle. Add shader fixtures, multipass render-to-texture, dynamic locks, reset loops and separate 9Ex tests. Run fixed-function and programmable games. |
| 3. D3D8 | d3d8.dll, shader handles and declarations, texture stages, streams, CopyRects, state blocks and reset through shared Metal code | x86 fixed-function and shader 1.x scenes match references with project d3d9.dll absent. Run a D3D8 game. |
| 4. Early Direct3D | Immediate mode interfaces 1/2/3/7, device enumeration, execute buffers, viewports, materials, lights, texture handles, transformed vertices, vertex processing and attached depth | Exercise execute-buffer branching, indexed draws, fog and mixed 2D/3D on the same surface. Run an early execute-buffer title and a D3D7 title. |
| 5. Glide | Windows glide2x.dll and glide3x.dll, then verify early glide.dll ABI. Implement context, swaps, vertex layout, TMUs, combiners, chroma key, palette/NCC, dithering, depth including W-buffer, fog and linear framebuffer access | Compare textured triangles, dual-TMU blending, LFB round trips and swaps per ABI. Run a Windows Glide game. DOS emulation is separate. |
| 6. Coverage | Inventory remaining legacy graphics entry points including retained mode, overlays, mode tests, low-depth palettes, unusual blit operations and D3D9 helper interactions. Track every gap explicitly. | Publish an interface and feature matrix with failing repros. Give retained mode a dedicated direct implementation if required for full coverage. |
| 7. Scaling and release | Optional scaling, performance, packaging and coexistence | Pass the scaling and release checks below. |

DirectX release numbers do not map one-to-one to DLLs or interface versions. DirectX 1 starts with DirectDraw. Early Direct3D comes through legacy interfaces. Do not invent d3d1 through d3d7 DLLs or claim complete coverage from a handful of working games.

### Direct3D 9 notes from TrackMania Nations Forever

The Schnitzel project observed these on December 21, 2026. They come from its DXVK log and have not been checked with LegacyMetal. TrackMania is a candidate first game for Stage 2. Compare against WineD3D, which Schnitzel now uses for it after DXVK 1.10.3 on MoltenVK hung the GPU.

- It is 32-bit and imports d3d9.dll and d3dx9_30.dll. It queries for IDirect3D9Ex and continues without it. It probes the NVHS FOURCC format, where unsupported is a valid answer.
- It creates a windowed 640×480 device with a 0×0 back buffer, meaning the window's size. It then resets to fullscreen A8R8G8B8 with an automatic D24S8 depth buffer, and resets again on changes.
- It can request a fullscreen size the display lacks, such as 2560×1664 on a 1470×956 desktop. Its window passed through sizes as small as 160×31. Reset and resize must survive both.
- It sets MULTISAMPLEANTIALIAS and CLIPPING render states.
- Test textured drawing with every pixel shader version early. A translation path there lost one sampler, so text vanished while untextured tests passed. Write independent tests, since the Schnitzel example is GPL-3.0.
- Rule out sound before judging speed. 32-bit x87 mixers in dsound.dll or wrap_oal.dll can take a whole core under Rosetta. Two `ps -M -p` samples a few seconds apart show the load per thread without pausing the game.

## Schnitzel compatibility

Treat [Schnitzel](https://github.com/Tennessene/Schnitzel) as a supported launcher from stage 0. Use the same Metal backend. Record the app revision, engine release and resolved graphics selection for each test. A Pfanne is Schnitzel's per-game Wine environment. Use a disposable one and launch through the app so its setup logic runs.

1. Review [RegistryPlan.swift](https://github.com/Tennessene/Schnitzel/blob/main/Sources/SchnitzelKit/Graphics/RegistryPlan.swift) and [WineRuntime.swift](https://github.com/Tennessene/Schnitzel/blob/main/Sources/SchnitzelKit/Wine/WineRuntime.swift) at the tested revision. Schnitzel manages d3d9 alongside newer DLLs. Its current managed list omits ddraw, d3d8 and Glide. Verify the engine can locate the host module and present the x86 DirectDraw probe without modifying the shared engine.
2. Start with a reversible game-local install. Test Wine AppDefaults overrides for the target executable only, preferring native DLLs for implemented modules. Save and restore previous values. Check actual loaded paths and the Metal log after launch, quit, relaunch and a graphics setting change. A successful fallback to Wine does not count. Test d3d9 explicitly against Schnitzel's managed selection, including Auto and DXVK.
3. Keep DXGI and D3D10–12 under Schnitzel's control. Verify a launcher or newer game in the same Pfanne still uses its selected renderer. Check High Resolution Mode, Force VSync and the Metal HUD. Treat the DLSS toggle as a separate setting until its behavior is verified.
4. Ship tested setup and removal instructions in docs/schnitzel.md. If setup overwrites required settings or host loading fails, document the precise conflict and design a minimal Schnitzel integration. An optional per-program legacy graphics selection should compose with existing graphics choices, support version rollback and restore previous overrides when disabled. Track native Components UI support separately from running games successfully.

## MetalFX and DLSS compatibility

Keep native-resolution presentation as the reference. Add nearest-neighbor integer scaling for pixel art and optional linear scaling. Then use [MetalFX spatial scaling](https://developer.apple.com/documentation/metalfx/mtlfxspatialscaler) when supported. Scale the final color image into the output extent, preserving aspect ratio, gamma and letterboxing. Test HUD readability, resize, unsupported devices and disabled mode.

[MetalFX temporal scaling](https://developer.apple.com/documentation/metalfx/mtlfxtemporalscaler) needs reliable frame inputs. Require valid color, depth, motion vectors, jitter and history reset information from an explicit integration. Validate motion units, depth direction, camera cuts and UI composition. Fall back to spatial or native output when inputs are missing.

[NVIDIA DLSS](https://forums.developer.nvidia.com/t/dlss-4-faq/321939) requires RTX hardware. Apple silicon cannot run native DLSS. A typical legacy game supplies no DLSS calls. Treat compatibility as an optional experiment for a specific game or mod that actually submits upscaling data. Capture its documented contract, verify resource access without a newer graphics API, and map supported super-resolution inputs to MetalFX with explicit user opt-in. Identify the active backend accurately. Return unsupported for missing inputs or incompatible API requirements. Do not advertise RTX, frame generation or ray reconstruction. Keep any D3D11/12 integration outside this project.

## Reference research and provenance

Use reference implementations for behavior and test ideas. They are never a fallback renderer. Record URL, revision, license, purpose and reuse decision in docs/references.md before incorporating source. Review individual file licenses and preserve required notices. Keep the project's distribution license undecided until dependencies are reviewed.

- [Wine](https://gitlab.winehq.org/wine/wine) ddraw, d3d8, d3d9, winemac and conformance tests provide ABI and behavior baselines. Compare to Windows when implementations disagree.
- [DXVK](https://github.com/doitsujin/dxvk) and [D7VK](https://github.com/ssj2son-gohan-ne/d7vk) provide state, shader and compatibility examples. Study their API behavior independently of their backend and forwarding choices.
- [Glide source archive](https://github.com/sezero/glide) helps identify version-specific exports and format semantics. Compare authorized dgVoodoo2 runs for visual differences. Use D3DMetal as a coexistence control.
- Consult MoltenVK variants, MetalVulkan, KosmicKrisp, vkd3d variants and Zink only for specific format, shader or synchronization problems. Verify project identity and revision first. Avoid a broad dependency survey that delays the first frame.
- For closed software, start with public documentation and controlled input/output tests on authorized copies. Where permitted, use [Ghidra](https://github.com/NationalSecurityAgency/ghidra) and [REA](https://github.com/janblade/REA) for focused interoperability analysis. Keep proprietary material local and separate from the implementation workspace. Check tool data routing before use. Pass only independently written behavioral specifications and original tests to implementation. Never copy proprietary code, disassembly, decompiler output, shader blobs, tables or assets. Document uncertainties and defer questionable reuse.

## Verification and release discipline

- Maintain docs/compatibility.md with game or probe version, architecture, API, macOS/GPU, runner version, overrides, observed renderer, result, artifact path and known issues. Distinguish untested, loads, renders, playable and verified. Use owned games and redistributable probes.
- Compare identical deterministic scenes against native Windows where available and separate Wine control runs. Require exact CPU pixel and HRESULT matches where defined. Document tolerances for GPU images. Check both raw readback and displayed output. Run relevant Wine tests and track individual divergences.
- Audit imports, loaded modules and a Metal frame capture to verify the actual rendering path. Check that no intermediate graphics API handles project draws. Exercise device teardown, repeated launches, fullscreen transitions, alt-tab, DPI changes and extended play. Track frame-time percentiles, pipeline compilation stalls, GPU waits and memory growth before optimizing.
- Package matching x86/x64 DLLs and host components with per-game overrides, dry-run installation, backups and rollback. Avoid global Wine changes and system DLL replacement. Verify uninstall restores prior configuration. Smoke-test existing DXMT and D3DMetal games before and after installation.
- End each coding session with the last passing command, current failure, relevant logs and next smallest test in docs/status.md. Keep this plan synchronized with actual results.

## Real-game testing and performance against WineD3D

Aim to beat WineD3D on comparable workloads while preserving rendering accuracy, game speed and stability. Treat that as a measurable goal. Start testing as each frontend becomes playable. Keep standalone Wine and CrossOver testing independent of Schnitzel integration.

### When a game is ready to test

The project owner can run games locally. At each milestone, list the next useful game test in docs/status.md. Supply the exact build, reversible setup and rollback commands, how to verify the active renderer, a repeatable scene and what results to return. Start with one available title per API family. Continue automated work while awaiting results.

| Coverage | Candidate games or workloads | What to check |
| --- | --- | --- |
| DirectDraw | Original StarCraft or Age of Empires II | Palette changes, scrolling, menus, cursor and focus recovery |
| Early Direct3D through 7 | Tomb Raider II or Gothic, plus execute-buffer probes | Texture seams, fog, depth, blending and mixed 2D/3D |
| D3D8 | Morrowind or GTA III | Outdoor draw distance, water and state changes |
| D3D9 and 9Ex | Half-Life 2 or original Skyrim, plus a dedicated 9Ex probe | Shader stutter, shadows, post-processing and device resets |
| Glide | Unreal or Diablo II with a Glide renderer | Gamma, transparency, filtering and framebuffer effects |

Verify the actual game edition, patch, renderer and loaded DLLs before crediting API coverage. Remasters, community patches and bundled wrappers can change the path. Fill gaps with targeted probes.

### Repeatable comparison

1. Compare LegacyMetal with the same runner's WineD3D where applicable. For DirectDraw identify the actual Wine presentation path. For Glide use a compatible wrapper as the control. Optionally compare working DXVK or D7VK configurations with MoltenVK, or dgVoodoo2 with DXMT. Keep all comparison stacks in separate controls.
2. Match hardware, power mode, runner, CPU translator, game build, save or replay, resolution, quality, frame cap and VSync. Disable optional scaling for the baseline. Check screenshots, timing and gameplay first. Flag missing effects, crashes and visual regressions before interpreting speed.
3. Record first-run shader stutter separately. After warm-up, alternate backends for at least three timed runs each over the same 60-second scene where practical. Use the same measurement method. Disable diagnostic readbacks, verbose tracing and frame captures during timing.
4. Report median results and run-to-run spread for average FPS, 1% lows and p99 frame time in milliseconds. Include load time, CPU/GPU utilization, memory, power and stability where measurable. For capped games emphasize missed frames, pacing and resource use. Mark unavailable measurements explicitly.
5. Link results from docs/compatibility.md with commit, settings, scene, measurement tool and sanitized evidence. Keep game files and saves local. Report wins, ties, regressions and unsupported cases separately. Treat differences within run variability as inconclusive. Turn reproducible failures into small regression tests before optimizing.
