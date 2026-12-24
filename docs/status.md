# Session 75

- The owner played TrackMania Nations Forever from Steam in Schnitzel, in fullscreen, on LegacyMetal. The pointer was stuck in an invisible box at the top left. The cause was LegacyMetal. The window covers the desktop, but the pointer was limited to an area as large as the game's resolution. Earlier tests of this game ran at the size of the desktop, where that cannot be seen.
- While a fullscreen picture of Direct3D 8 or 9 is up, the program now gets [pointer, window and screen sizes in its own resolution](compatibility.md#pointer-in-fullscreen-direct3d-9), and the real pointer reaches the whole picture. It works on branch fullscreen-pointer.
- The Direct3D 9 probe checks this at five sizes. All 18 hidden suites and `make test hosts test-ddraw` passed on the three engines. Hidden runs send mouse messages, but do not move the real pointer.
- The visible Direct3D 9 probe moves the real pointer and passes on CrossOver, x86 and x64. In TrackMania, with the owner's settings below the desktop's resolution, a button at the top right [works now and did not before](logs/trackmania/pointer.log). Two earlier tries showed nothing, because the game was not in front and because the clicks hit no button.
- Not checked: a race with the mouse, the game started from Schnitzel, and Halo and Unreal Tournament 2003 with this change. The visible probes ran on CrossOver only.
- The repository is public since this session, with a note about the early stage in the README. Files and history were searched for private data first. There is no license yet.
- `make release` packs a zip that Schnitzel can import after unpacking. The [import and a Pfanne that uses it](logs/release/import.log) work in a throwaway data folder. The app's own window for it was not used.
- The Mac half only ran on macOS 27.2 and newer until now, because no older version was named when building. It is built for macOS 14 now, as Schnitzel. All 18 hidden suites, the component check and the unit tests passed with that. The visible suites and games were not run with it, and no older system was tried.
- [Version 0.1.0](https://github.com/Tennessene/LegacyMetal/releases/tag/v0.1.0) is published as a prerelease with [this text](releases/0.1.0.md). The public download is the same file as the one packed here. No game was run with this exact build before.
- DirectDraw still limits the pointer to the area of the mode, as before.

# Session 74

- Halo and TrackMania look right on CrossOver with the changes to texture updates and event queries of session 73, which are on the branch d3d9-gaps.
- Halo's benchmark [averaged](logs/halo/events.log) 42.2 and 47.7 frames per second with them, and 49.4 and 49.1 without, on battery. That is close to the usual spread, but both runs were slower. Event queries divided the work of each picture in two. They no longer do. With the final code it averaged 51.4 and 51.0, and 51.8 and 49.0 without the changes, so no speed is lost. A round before that, while the battery charged from 15 percent, was slow with both builds and disturbed, so it does not count.
- Checked [what the Direct3D 9 device says about itself](compatibility.md#direct3d-9-the-remaining-calls) and fixed what was not true, among it offered formats that could not be made and locks that lost pixels.
- Three partial tasks of Stage 2 are done: capability reports, checks of shader tokens, and draw batching. The visible suite on CrossOver showed that long present intervals wait as long as they should.
- `make test hosts test-ddraw`, all eighteen hidden suites on the three engines and every probe from the rebuilt component folder passed. Afterwards two checks were added to the Direct3D 9 probe, one of them for visible runs only, and the hidden suite was run again on CrossOver only.
- TrackMania looks right on CrossOver with the final code. Halo ran its benchmark with it, without pictures being compared. Not run with it: all other games, and the visible suites except Direct3D 9 on CrossOver. The messages between the DLL and its Metal side changed, so both have to be replaced together.
- The first builds of the new checks failed: a name was used twice, the Makefile did not know the new files, and the tests themselves held on to surfaces. Those were faults of the tests.
- The owner's own Halo still has the build from before session 65.
- The work on Direct3D 9 is merged into main and pushed.
- Checked [Schnitzel's choice of LegacyMetal for Direct3D 9](schnitzel.md#direct3d-9-beside-auto-and-dxvk). It works on Auto and WineD3D. In a Pfanne that uses DXVK for everything the choice has no effect, which was a fault in Schnitzel. It is fixed on its branch legacymetal, commit f9d9db3, not pushed yet. No real Direct3D 9 game was started from the app or by Steam.
- Next, the open parts of Stages 1, 4 and 5, see progress.json.

# Session 73

- The brightness curve of DirectDraw is merged into main and pushed.
- `make component` holds the three DLLs of Glide now. Every probe [passes hidden from that folder](logs/component/schnitzel.log) on Schnitzel's engine, x86 and x64, which `make schnitzel-component-offscreen` checks in about a minute.
- Wine only loads Glide from the folder when a file with its name is in the prefix or beside the game, since Wine has no Glide itself. So the folder has [placeholders](schnitzel.md#glide-needs-a-placeholder). Schnitzel puts them into a Pfanne on its branch legacymetal, where [all three probes pass](logs/component/schnitzel-pfanne.log). The [Unreal Tournament demo of 1999](logs/component/schnitzel-pfanne.log) was played there for 25 seconds, without sound. The branch is not in Schnitzel's main yet.
- The first run of the new check failed, because it counted the unsupported calls that the DirectDraw probe makes on purpose. The check was wrong, not the DLL.
- The hidden suites of Direct3D 8, Direct3D 9 and Glide passed on the three engines with the current build, and so did `make test hosts test-ddraw`. Session 72 had left them out after the brightness curve.
- The white glare on the road in TrackMania's highest level is [the game's own effect](logs/trackmania/glare.log). CrossOver's Direct3D 9 shows the same with the same answers. Nothing in LegacyMetal had to change, and it still answers as Wine does, so the game does not pick that level by itself.
- A first try of that comparison ended at once, because the DLL in between lacked a function. The two runs after it were complete.
- Built most of the [rarer parts of Glide](glide.md#rarer-parts-as-built): smoothed edges, the depth test against the bias, blending with the color before fog, the alpha plane, fog on written pixels, packed pixels, byte orders and texture files. The hidden Glide suites passed with them on the three engines and from the component folder. Some rules are assumptions, which the page names.
- Built the [depth picture behind a viewport](compatibility.md#direct3d-1-to-3-the-first-part) for Direct3D 1 to 3. With it the hidden suites of DirectDraw, Direct3D 1 to 3 and Direct3D 7 passed on the three engines, and every probe from the component folder.
- Raster operations while drawing stay out on purpose, because the device reports that it has none.
- Built [packing of compressed textures](compatibility.md#direct3d-7-the-first-part), with stretching, mirroring and color keys. With it the hidden suites of DirectDraw, Direct3D 1 to 3 and Direct3D 7 passed on the three engines, and every probe from the component folder. That was the last open part on the list of Stage 4. No game was played since.
- The vertices of Glide got larger for the new parts. Unreal Tournament and Slave Zero were played again on CrossOver, visibly and without sound in the first, for 21 and 38 seconds. They look as before by eye, and nothing was logged as unsupported.
- Ran the [exit tests of Stage 2](logs/d3d9/exit.log): the visible suites of Direct3D 9 and Halo on the three engines, and TrackMania on the two that had not played it. CrossOver and Schnitzel's engine meet them. Halo is right on stock Wine as well.
- On stock Wine 11.23 TrackMania has wrong textures, with Wine's own Direct3D 9 in the same way. It sometimes ends while starting, also with Wine's own. Two of four full starts with LegacyMetal showed no window for 96 seconds. That did not happen again in seven more starts and is not explained, so that exit test stays partial.
- Compared [memory pools, compressed solids and queries](compatibility.md#direct3d-9-the-remaining-calls) of Direct3D 9 with CrossOver's own, and fixed what differed: UpdateTexture, untold writes, event queries and priorities. All hidden suites passed with this, except DirectDraw, Glide, Direct3D 7 and Direct3D 1 to 3 on Schnitzel's engine and the component check, which were not rerun. This is on the branch d3d9-gaps. No game was played with it, so Halo and TrackMania have to run before a merge.
- Still partial in Stage 2: capability reports, checks of shader tokens, and draw batching, besides stock Wine.
- Not run: the other visible suites, activation on Schnitzel's engine, and all other games. In TrackMania, the start and the first seconds of one track were compared.
- The owner's own Halo still has the build from before session 65.
- The owner imported LegacyMetal in the app, chose it for the demo and played it in a D3DMetal Pfanne. On Auto the demo still runs, in a window, because it falls back to [its own software renderer](logs/component/schnitzel-pfanne.log).
- The app's texts name Direct3D and Glide now, on Schnitzel's branch legacymetal.
- Next, a game that Steam starts, or the open parts of Stages 2, 4 and 5. Stage 2 also has partial tasks and its exit tests open, see progress.json. A question for real Windows: whether a GeForce allows blending for A8, A8L8, V8U8 and Q8W8V8U8.

# Session 72

- Stage 5 has begun. [Glide 2](compatibility.md#glide-2-the-first-part) stands on the Direct3D core as glide2x.dll, with an export for every function in the published header and nine more.
- Its probe passes hidden and visible on the three engines, and `make test hosts test-ddraw` passed. The core did not change, so the suites of DirectDraw and Direct3D were not rerun.
- The [Unreal Tournament demo of 1999](compatibility.md#unreal-tournament-demo-of-1999) plays through Glide on the three engines and looks like its own Direct3D renderer. Sound, losing the foreground and long play are untried.
- The picture of Glide has a window of its own. The game stopped drawing when its window was changed.
- Some rarer parts were left out of Glide 2 in this session. Most were built in session 73.
- The [early glide.dll](compatibility.md#early-glide) is built as well. Its probe passes hidden and visible on the three engines. No game has used it, and its names were not compared with a real one.
- With all three versions, the exit tests of Stage 5 are met on the three engines. Open in Stage 5 are a game for glide.dll, the rarer functions, and dithering, which has nothing to do with 8 bits for each color.
- [Glide 3](compatibility.md#glide-3-the-first-part) is built on the same code, as glide3x.dll. Its probe passes hidden and visible on the three engines. The [Slave Zero demo](compatibility.md#slave-zero-demo) plays through it on CrossOver, with a test launcher that passes over two instructions of Windows 98.
- After the code was divided between both versions, the probe of Glide 2 passed again everywhere, and Unreal Tournament was played again on CrossOver only.
- ddraw.dll has a [brightness curve](compatibility.md#brightness-curve-of-directdraw) now, and Direct3D 3 begins without highlights. Both came from Slave Zero, whose Direct3D version looks right since then. The messages between the DLL and its Metal side have version 11, so both have to be replaced together.
- Checked once after Glide, as the owner decided: Halo, TrackMania and the Unreal Tournament 2003 demo on CrossOver with the current build. [Nothing changed](logs/games-after-glide.log) in their pictures, and nothing new is reported as unsupported. Halo's benchmark averages 51.5 frames per second, against 46 to 51 before. The first run after a new build has about 7 seconds of extra pauses while Metal compiles shaders, and they are gone in the second. The three games were not rerun on the other two engines.
- The owner's own Halo still has the build from before session 65.
- Next, the three DLLs of Glide in `make component`, and the open parts of Stage 2: the glare in TrackMania and choosing LegacyMetal in Schnitzel.

# Session 71

- The hidden suites that session 70 left out passed with its code: Direct3D 8 and 9 on the three engines, and Direct3D 7 on Schnitzel's engine. With session 70's runs, every hidden suite of DirectDraw and Direct3D 1 to 3, 7, 8 and 9 has passed on the three engines.
- Nine visible suites passed as well: Direct3D 1 to 3 and Direct3D 7 on the three engines, and DirectDraw, Direct3D 8 and Direct3D 9 on CrossOver.
- [Chicken Tournament](compatibility.md#chicken-tournament) starts with this code in a window and in fullscreen, and was watched up to the first seconds of play. It loads more slowly than before, and so did the one run on CrossOver's own ddraw.dll.
- Early Direct3D is merged into main.
- The [Tomb Raider II demo](compatibility.md#tomb-raider-ii-demo) runs on Direct3D 2 without any change to LegacyMetal, in a window and in fullscreen on CrossOver, and looks like CrossOver's own. It uses no execute buffers.
- The owner's own Halo still has the build from before session 65.
- The [Monster Truck Madness trial](compatibility.md#monster-truck-madness-trial) races in fullscreen with execute buffers on CrossOver, where CrossOver's own ddraw.dll cannot switch to fullscreen. Its smoke is solid, probably as the game asks for it, but there is no working version to compare with.
- LegacyMetal can log the kinds of execute buffer instructions. With this last change the hidden suites of DirectDraw, Direct3D 1 to 3 and Direct3D 7 passed on the three engines. The visible ones were not rerun after it.
- All three games of Stage 4 also run on [stock Wine](logs/early-games-stock.log) and [Schnitzel's engine](logs/early-games-schnitzel.log).
- Built for [early Direct3D](compatibility.md#direct3d-7-the-first-part): compressed, gray, alpha, bump and cube textures. Checked fog by table, clip planes and stencil, which needed no change.
- With this code the hidden suites of DirectDraw, Direct3D 1 to 3 and Direct3D 7 passed on the three engines, and the visible ones of Direct3D 1 to 3 and 7 as well. One DirectDraw check expected no compressed formats. It expects five now. The visible suites of DirectDraw were not rerun. The three games look the same as before on stock Wine and were not rerun on the other two.
- The exit tests of Stage 4 are met on the three engines: branches in execute buffers, indexed draws, fog, 2D and 3D on one surface, a game with execute buffers and one with Direct3D 7.
- The owner wants to compare with real Windows, for every version of DirectX. The PC for it is out of reach for now, so this comes later.
- Built the rest of the rare parts of [Direct3D 1 to 3](compatibility.md#direct3d-1-to-3-the-first-part): patterns, stippled alpha, spans, picking, drawing on surfaces with a palette, and calls from several threads.
- Pictures of early Direct3D [go to the display directly](compatibility.md#direct3d-7-the-first-part) now, without waiting for them and copying them twice. Chicken Tournament rose from about 400 to 600 to 770 frames per second on stock Wine. Monster Truck Madness and the Tomb Raider II demo keep their own limits of 60 and 30.
- The slowness of Chicken Tournament on Schnitzel's engine comes from that engine's music. Without music it is as fast as elsewhere.
- The last code passed `make test hosts test-ddraw`, all fifteen hidden suites, the visible ones of DirectDraw and of Direct3D 1 to 3 and 7 on the three engines, and those of Direct3D 8 and 9 on CrossOver. The three games run on all three engines. Not rerun were the activation suites, the visible suites of Direct3D 8 and 9 on the other two engines, Halo, TrackMania and the Unreal Tournament 2003 demo.
- Twice the first key for Tomb Raider II was lost on stock Wine, each time in the first start after a pause. Later starts were fine.
- Left in Stage 4: a depth picture behind a viewport, raster operations while drawing, and packing compressed textures.
- Stage 5 is prepared, not begun. The [Glide plan](glide.md) lists what to build, and the Unreal Tournament demo of 1999 is downloaded as its game. It has not been set up or started. Its installer names a license file that the download does not hold. The owner knows and agreed to run the demo unchanged.
- The owner allows dgVoodoo2 as a reference for the whole project. It is not downloaded.
- Next, glide2x.dll and its probe. After Glide, one check of Halo, TrackMania and Unreal Tournament 2003 for everything that changed in the core since session 65 to 68, as the owner decided.

# Session 70, stopped midway

- Built [Direct3D 1 to 3](compatibility.md#direct3d-1-to-3-the-first-part) with execute buffers, and textures with a color key. The probe passes hidden on the three engines.
- `make test hosts test-ddraw`, the hidden DirectDraw suites on the three engines, and hidden Direct3D 7 on CrossOver and stock Wine passed with this code.
- Not run with this code, because the owner stopped the session: hidden Direct3D 7 on Schnitzel's engine, all suites of Direct3D 8 and 9, everything visible, and all games. The core and the Metal side changed, so these have to run before a merge.
- All of early Direct3D is on the branch early-direct3d and not merged.
- The owner's own Halo still has the build from before session 65.
- Next, those runs, then the merge, then a game of that time that uses execute buffers.

# Session 69

- Stage 4 has begun. The [first part of Direct3D 7](compatibility.md#direct3d-7-the-first-part) stands on the shared core inside ddraw.dll, and its probe passes hidden and visible on the three engines.
- [Chicken Tournament](compatibility.md#chicken-tournament), a free game for DirectX 7, runs in a window and in fullscreen on CrossOver.
- The hidden suites of DirectDraw and Direct3D 7, 8 and 9 passed on the three engines with the final code. Visible on the final code were Direct3D 7 on the three engines and DirectDraw on CrossOver. DirectDraw on the other two passed visibly before the last changes for fullscreen views. The visible suites of Direct3D 8 and 9, the activation suites and the other games were not rerun.
- One test expected that DirectDraw reports no 3D. It expects 3D now.
- This work is on the branch early-direct3d and not merged. DirectDraw reports 3D while Direct3D 1 to 3 are missing, which can stop older 3D games that ran without it.
- The owner's own Halo still has the build from before session 65.
- Next, the interfaces of Direct3D 1 to 3 with viewports, materials and lights as objects, then execute buffers. Then the missing textures of Direct3D 7, and showing pictures without fetching them back.

# Session 68

- Built [dashed lines](compatibility.md#direct3d-8-the-first-part), the last drawing feature that Direct3D 8 missed. Its rules follow OpenGL's line stipple, because CrossOver's own version ignores them and nothing else could be compared.
- The hidden suites of Direct3D 8 and 9 passed on the three engines, the visible one of Direct3D 8 as well, and that of Direct3D 9 on CrossOver. DirectDraw was not rerun, since its code did not change.
- The Unreal Tournament 2003 demo shows the same picture and makes the same kinds of draws with the new build. Halo and TrackMania were not rerun.
- The owner's own Halo still has the build from before session 65.
- Every task of Stage 3 is done. In the demo, its highest settings, sound, losing the foreground and three maps are unchecked, and no game has shown a lasting mark on a wall.
- Next, a game for Stage 4, early Direct3D, or the open parts of Stage 2: the glare in TrackMania and choosing LegacyMetal in Schnitzel.

# Session 67

- The visible Direct3D 8 suite passes on stock Wine and Schnitzel's engine too, and the [demo of Unreal Tournament 2003](compatibility.md#unreal-tournament-2003-demo) runs on both with the same picture as on CrossOver. The exit tests of Stage 3 are met on all three engines.
- Fixed a blurred picture on stock Wine. macOS smoothed LegacyMetal's own view when a Retina display enlarged it. It concerned every game there, and not the other two engines.
- After the fix, `make test hosts` and all three visible suites on stock Wine passed: DirectDraw, Direct3D 9 and Direct3D 8. The suites on CrossOver and Schnitzel's engine were not rerun after it, since they do not use this code.
- Left in Direct3D 8: dashed lines are not built, and no game has shown a lasting mark on a wall. In the demo, its highest settings, sound, losing the foreground and three of its maps are unchecked.
- The owner's own Halo still has the build from before session 65.
- Next, a game for Stage 4, early Direct3D, or the open parts of Stage 2: the glare in TrackMania and choosing LegacyMetal in Schnitzel.

# Session 66

- Direct3D 8 has its first game. The [demo of Unreal Tournament 2003](compatibility.md#unreal-tournament-2003-demo) started at the first try on CrossOver, in a window and in fullscreen. It looks like CrossOver's own Direct3D 8 and is faster in its own benchmark, 55 and 61 frames per second against 44 and 43.
- Shadows and glows that use the old depth bias look right with LegacyMetal's larger step. No lasting mark of a shot was seen on either version, so that part stays open.
- No code changed. The test suites were not rerun.
- The owner's own Halo still has the build from before session 65.
- Next for Stage 3: the demo and the visible suite on stock Wine and Schnitzel's engine, losing the foreground in the demo, its highest settings and its other maps. Dashed lines are still not built.

# Session 65

- Checked [what was only written before](compatibility.md#direct3d-8-the-first-part) in Direct3D 8, from cube textures to several threads. It passes hidden on the three engines and visibly on CrossOver, on x86 and x64. The visible run also loses and regains a fullscreen device. The visible runs on stock Wine and Schnitzel's engine are missing.
- Compared every starting state, capability and format answer with CrossOver's own d3d8.dll and fixed the faults this showed. The most important ones: state blocks left out the depth bias, and drawing in a window was not reported as possible.
- One step of the old depth bias is about 256 times larger than CrossOver's. This is deliberate and close to what DXVK does. A game has to confirm it.
- d3d8.dll is part of `make component` and passes from there on Schnitzel's engine, hidden.
- The first visible run failed because the test's second window was covered by another program. The test keeps it on top now.
- The hidden Direct3D 9 suites passed on the three engines and the visible one on CrossOver. The hidden DirectDraw suite passed on CrossOver. The other DirectDraw suites were not rerun.
- TrackMania and [Halo](logs/halo/session-65.log) look right on the new build, which has the corrected depth test of a new device. The new build averages 47.5 frames per second in Halo's benchmark and the one before 48.2, two runs each. Single runs of the same build differ by up to 5, so this shows no loss.
- The owner's own Halo still has the build before.
- Next, a game for Direct3D 8. The free demo of Unreal Tournament 2003 is a candidate, and its download needs the owner's approval. Dashed lines are the one drawing feature of Direct3D 8 that is not built.

# Session 64

- [TrackMania Nations Forever](compatibility.md#trackmania-nations-forever) runs a solo race. Its pictures were compared with CrossOver's own Direct3D 9.
- Fixed four differences: blurred panels, clouds and car paint, sharp textures, and reflections on metal. All came from what LegacyMetal reported about itself, not from drawing. It names a GeForce 8800 GTX now and counts free memory.
- Asking for pixel counts no longer splits the work of a picture. LegacyMetal's share of the time in TrackMania fell from about 14 to 4 percent. The frame rate stayed the same, because the game's own code takes the rest.
- Added Q16W16V16U16, L6V5U5 and X8L8V8U8, and checks for all of this, including a mirror like the game's.
- Passed `make test hosts test-ddraw` and the hidden Direct3D 9 suites on the three engines, and the visible one on CrossOver. After that, one answer about four formats changed. The hidden Direct3D 9 suites passed on the three engines with the final code, and the visible one on CrossOver.
- The hidden DirectDraw suites passed on the three engines, the visible ones were not rerun. Halo was installed again. It looks the same as on CrossOver's own Direct3D and is as fast as before.
- The final build was seen in a race and matches CrossOver's picture. TrackMania counts as the fixed-function game.
- Its speed did not improve with low power mode off. The battery was nearly empty, so measure again.
- A restart emptied /private/tmp and with it every game folder, including the owner's Halo. TrackMania and Halo are set up again in a folder that a restart does not empty.
- Stage 3 has begun. The [first part of Direct3D 8](compatibility.md#direct3d-8-the-first-part) passes its probe hidden on the three engines and agrees with CrossOver's own. It also uncovered a wrong starting state in Direct3D 9, now fixed. The Direct3D 9 suites passed again hidden. Halo and TrackMania were not rerun after that fix.
- Next, the unchecked parts of Direct3D 8, a visible run, and a game for it. Open in Stage 2 are the glare at TrackMania's highest level and the choice of LegacyMetal in Schnitzel.

# Session 63

- Built the [calls that Direct3D 9 still missed](compatibility.md#direct3d-9-the-remaining-calls): ProcessVertices, blended vertices, free border colors, depth copies, time stamps, palettes, lockable depth, shared handles, curved patches, wrapped coordinates and smaller ones. The same section lists what was left out and why.
- Halo's old mode, started with -useff, [shows its rifle and soldiers now](compatibility.md#direct3d-9-the-remaining-calls). CrossOver's own Direct3D does not. The game also corrected a wrong assumption about ProcessVertices that the first tests had missed.
- Passed `make test hosts test-ddraw` and all hidden and visible suites of DirectDraw and Direct3D 9 on the three engines. The two activation suites and the other games were not rerun.
- Fixed an [older fault that the visible runs showed](compatibility.md#direct3d-9-the-remaining-calls). The first picture of a window could be dropped right after LegacyMetal moved to it, on CrossOver and Schnitzel's engine. The build of session 62 failed the same check in 2 of 3 runs. Low power mode made it frequent. With the fix, every visible run passed.
- Several of these features do not exist in Wine, and there was no real Windows. For them only the documentation and our own calculation stand behind the expected values.
- Low power mode was on and [halves Halo's speed](compatibility.md#direct3d-9-the-remaining-calls), with the old build as well. Repeat the benchmark without it. Halo's old mode went from 15 to 23 frames per second, both in low power mode, since ProcessVertices writes its result on the Metal side and no longer waits. After that change only the Direct3D 9 suites were rerun, hidden on the three engines and visible on CrossOver.
- Schnitzel's engine waits about 40 seconds for a service of Wine (RpcSs) before the first program of a new prefix starts. That is the engine and not LegacyMetal. It makes its test runs the slowest.
- Stage 2 is not finished. Halo counts as its game with shaders. It still needs a game that really uses the [fixed-function pipeline](compatibility.md#direct3d-9-the-remaining-calls), and the choice of LegacyMetal in Schnitzel.
- [TrackMania Nations Forever](compatibility.md#trackmania-nations-forever) started at the first try and shows its menu. Most of its draws there use the old pipeline, so it fits as the fixed-function game.
- Next, drive it into a race, compare its pictures with CrossOver's own Direct3D 9, and try its quality settings and speed.

# Session 62

- Explained the [missing muzzle flash in Halo](compatibility.md#halo-combat-evolved). Halo's video settings were low, with decals off and particles low. With them on, the flash and bullet holes appear and look like those on CrossOver's own Direct3D.
- The comparison did show a real fault. Halo asks for occlusion queries, LegacyMetal refused them without a message, and glows on weapons were missing or dim. Occlusion queries work now and the glow matches CrossOver's closely.
- Passed `make test hosts test-ddraw` and the Direct3D 9 suites on the three engines, hidden and visible. The hidden DirectDraw suites pass as well, and its visible ones were not rerun.
- Blood splats are decals and were turned off as well. With decals on, the owner sees alien blood.
- Halo's low settings are [its own defaults](compatibility.md#halo-combat-evolved) and do not depend on the graphics card that LegacyMetal reports.
- Measured [Halo's speed](compatibility.md#halo-combat-evolved) with its own benchmark. LegacyMetal averages 49 to 52 frames per second and CrossOver's own Direct3D 38.
- [Halo runs in fullscreen](compatibility.md#halo-combat-evolved) and survives losing and regaining the foreground, also with Command-Tab. Its menu cursor can then be apart from the pointer of macOS, on CrossOver's own Direct3D as well.
- Halo also runs on [Schnitzel's engine](compatibility.md#halo-combat-evolved). On stock Wine 11.23 and on the stable 11.0 it draws correctly when it starts, but many starts fail, with Wine's own Direct3D too. The fault is in Wine.
- All of LegacyMetal takes [5 to 6 percent of the time](compatibility.md#halo-combat-evolved) in Halo's benchmark, so there is little left to gain there.
- The suites pass on stock Wine 11.0 as well.
- Added [most of what Stage 2 still missed](compatibility.md#direct3d-9-the-rest-of-stage-2) in Direct3D 9: lighting, coordinate transforms, clip planes, point sprites, multisampling, GetDC, more windows, depth textures, textures in vertex shaders, repeated draws, gamma, several threads and 9Ex. All suites pass on the three engines, the Direct3D 9 ones also visible. DirectDraw ran hidden only on the final code.
- Stage 2 is not finished. It still needs a game on the fixed-function pipeline, a second game with shaders, and the choice of LegacyMetal in Schnitzel. These need downloads or changes outside this repository. The section above lists the calls that are still missing.
- Next, ProcessVertices, which Halo's old mode asks for, and a game that uses lighting. Try Halo again on Wine 12.0 when it is out.

# Session 61

- [Halo: Combat Evolved](compatibility.md#halo-combat-evolved) runs. It is the first Direct3D 9 game on LegacyMetal, and it reached the first mission at the first start.
- Added the one call that it missed. The hidden Direct3D 9 suites pass on the three engines, and so does `make test`. The visible Direct3D 9 suites passed as well before the merge. DirectDraw was not rerun, since its code did not change.
- The owner sees no muzzle flash from the assault rifle, and alien blood may be missing. This is open. A first scripted comparison was not conclusive, because the rifle never fired in it.
- LEGACYMETAL_TRACE=1 now logs every new kind of draw once. Refused formats, point sprites and clip planes are logged as unsupported. Halo logs none of them up to the checkpoint in the first mission.
- Next, compare Halo's pictures with another Direct3D 9, measure its speed, and try fullscreen and the other two engines.

# Session 60

- Cube textures, volume textures and automatic mip levels work and [pass on the three engines](compatibility.md#direct3d-9-cube-and-volume-textures).
- Passed `make test hosts test-ddraw` and all DirectDraw and Direct3D 9 suites, hidden and visible, on the three engines. The games were not rerun.
- [Halo: Combat Evolved](compatibility.md#halo-combat-evolved) is the first Direct3D 9 game to aim for. It needs an installation by the owner and the official patch, whose download needs approval.
- Next, install Halo in a disposable bottle, run it, and fix what it hits.

# Session 59

- The first part of step 4 of the [Direct3D 9 plan](direct3d9.md) works: depth, stencil, four render targets, float formats, sRGB, fog, state blocks, event queries and cursors. They [pass on the three engines](compatibility.md#direct3d-9-depth-and-state).
- Passed `make test hosts test-ddraw` and all DirectDraw and Direct3D 9 suites, hidden and visible, on the three engines. The games were not rerun.
- A simple game that uses shaders or plain 2D now has a real chance. Games with fixed-function lighting, cube maps, several threads or antialiasing will show faults.
- Test runs left 152 prefixes with about 93 GB behind and nearly filled the disk. A run that passes now deletes its prefix and keeps its logs. A failed run keeps everything, and so does LM_KEEP=1.
- Next, try a first game and let it decide the order of lighting, cube textures and the rest.

# Session 58

- Step 3 of the [Direct3D 9 plan](direct3d9.md) works. Shaders of models 1 to 3 are translated to Metal and [give the expected colors](compatibility.md#direct3d-9-shaders) on the three engines. The translator is ported from mtld3d, see [NOTICES.md](../NOTICES.md).
- Passed `make test hosts test-ddraw` and all DirectDraw and Direct3D 9 suites, hidden and visible, on the three engines. The games were not rerun.
- `make test` now also feeds damaged shaders to the translator under the address sanitizer. That found and fixed a crash.
- No game can run yet. Depth buffers, automatic depth stencils and state blocks are missing, and many games also need several render targets, cube textures, sRGB and lighting.
- Next, step 4, starting with depth and state blocks.

# Session 57

- Step 2 of the [Direct3D 9 plan](direct3d9.md) works. Buffers, vertex declarations, 2D textures and fixed-function draws [pass on the three engines](compatibility.md#direct3d-9-triangles-and-textures).
- Passed `make test hosts test-ddraw` and all DirectDraw and Direct3D 9 suites, hidden and visible, on the three engines. The games were not rerun.
- Two visible runs failed once first. A 64-bit Direct3D 9 run from the component folder did not get its foreground back after minimizing, and the DirectDraw suite on Schnitzel's engine missed one presentation timestamp. Four repeats of the first and three of the second passed. Lost focus is the likely cause but was not shown. The probe now waits up to five seconds for the foreground and logs who has it.
- The Direct3D 9 probe now ends itself after 90 seconds, and test prefixes write crashes to the log instead of showing a dialog.
- No game can run yet. Missing for a first simple one are depth buffers, automatic depth stencils, state blocks and lighting. Most later games also need shaders.
- Next, step 3: port the shader translator from mtld3d. Its source has to be downloaded, which needs approval.

# Session 56

- Step 1 of the [Direct3D 9 plan](direct3d9.md) works. The [probe](compatibility.md#direct3d-9-device) passes hidden and visible on CrossOver, stock Wine and Schnitzel's engine, on x86 and x64. It found four bugs, all fixed.
- d3d9.dll is part of `make windows` and `make component`. Run `make crossover-d3d9`, `make schnitzel-d3d9 ENGINE=...` and `make stock-d3d9 ENGINE=...`, each also with `-offscreen`. `tools/d3d9.sh --control` checks the runner's own Direct3D 9.
- Passed `make test hosts test-ddraw` and all DirectDraw suites, hidden and visible, on the three engines. The games were not rerun.
- No game can run yet. The related Stage 2 tasks are partial.
- Next, step 2: vertex buffers, declarations, textures and a triangle with the fixed-function pipeline.

# Session 55

- Started Direct3D 9. The [command stream](../bridge/gpu.h) and its [Metal side](../metal/gpu.inc) work, checked by the native test. d3d9.dll builds for x86 and x64 with a device, surfaces, clears, copies, Reset and Present.
- d3d9.dll has never been loaded in Wine. It has no probe yet, and no Stage 2 task is done.
- `make test hosts`, `make crossover-offscreen` and `make schnitzel-offscreen` pass, so DirectDraw still works with the shared changes. The visible suites and stock Wine were not rerun.
- Next, write the Direct3D 9 probe and its test script, then run it on the three engines.

# Session 54

- Decided to write our own Direct3D 9 and borrow from zlib and MIT projects. The [plan](direct3d9.md) names the sources and the first steps. No code yet.
- Next, a d3d9.dll that creates a device, clears and presents.

# Session 53

- [Controls inside a game window](compatibility.md#windows-over-the-picture) are visible now, several desktop locks work, and programs can start fullscreen from a maximized window.
- Found and fixed a dropped picture. After a pause with window changes, macOS did not show the next pictures, on CrossOver and stock Wine alike. The host now repeats the last picture until it is confirmed.
- Message boxes over a fullscreen picture appear in front of it. The primary is lost while one is active, as with Wine's DirectDraw.
- Passed `make test hosts test-ddraw` and all suites on the three engines. Four games match exactly.
- Left in Stage 1 are GDI drawing into a fullscreen window, restoring from the AppKit thread and older macOS, and a comparison with real Windows.

# Session 52

- FreakOut and Outpost are the [first real games on DirectDraw 7](compatibility.md#freakout-and-outpost). Both run on CrossOver, stock Wine and Schnitzel's engine without changes for them.
- Reviewed every DirectDraw method. The result is the [coverage table](directdraw.md). Closed the gaps that programs could meet at startup: classic display modes, COM creation, video memory reports, alpha surfaces and raster operations on the desktop.
- Passed `make test hosts test-ddraw` and all suites on the three engines. StarCraft and Cave Story still match exactly.
- Open in Stage 1 are the five points at the end of the coverage table.
- [Chicken Tournament](references.md#test-program-candidates) is a free Direct3D 7 game for Stage 4.

# Session 51

- LegacyMetal runs on [stock Wine 11.23](compatibility.md#stock-wine). It lacks the driver table that CrossOver has, so the host adds its own view to the window. All three suites pass on x86 and x64.
- Cave Story draws correctly there but crashes on quit, and StarCraft crashes early. Both faults also occur with Wine's own DirectDraw, so they are not in LegacyMetal.
- Passed `make test hosts test-ddraw`, all CrossOver, Schnitzel and stock Wine suites. One visible Schnitzel run lost a timestamp and passed on rerun.
- Try a stable Wine release before treating the two game crashes as typical of stock Wine.
- Next, audit each partial Stage 1 task against its methods. A real DirectDraw 4 or 7 game is still needed.

# Session 50

- Closed [a batch of Stage 1 gaps](compatibility.md#stage-1-gaps): surfaces over program memory, raster operations without a pattern, copies between all RGB formats, private data, cooperation without a window, level changes with a primary, and flip intervals.
- Review of the change found two bugs that the first probes missed. A desktop copy that names SRCCOPY was refused, and a refused draw overwrote program memory. Both have probes now.
- Passed `make test hosts test-ddraw`, the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel`. The minimize step passed in every run. StarCraft and Cave Story matched all 9,109 checked pictures.
- Flip intervals ran longer than asked in the visible probes, which wait for verification. Their real pace is not measured.
- Next, audit each partial Stage 1 task against its methods, then close what is left. Stock Wine needs an install and a DirectDraw 4 or 7 game needs a download, both with approval.

# Session 49

- StarCraft and Cave Story were [rerun with the session 48 build](compatibility.md#rerun-after-sessions-47-and-48). Every checked picture was exact and nothing new was unsupported. No code changed.
- These games show no regression, but nothing shows that they use mode changes with a primary or several locks. ZSNES was not rerun.
- Next, handle surfaces over the program's own memory (DDSD_LPSURFACE).

# Session 48

- A surface can hold [several separate locks](compatibility.md#several-locks-on-one-surface) at once. Its changes appear together after the last one ends.
- Passed `make test hosts test-ddraw`, the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel`. The minimize step passed in every run.
- No game has exercised this yet. The desktop primary in a window still allows one lock. The error for overlapping locks is a project choice.
- Next, handle surfaces over the program's own memory (DDSD_LPSURFACE).

# Session 47

- Programs can [change the display mode](compatibility.md#mode-changes-with-an-existing-primary) while they still hold a primary surface. The old one is lost, as on Windows. The pointer area now also follows a change to a larger mode.
- Passed `make test hosts test-ddraw`, the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel`. The minimize step passed in every run.
- No game has exercised this yet. Changing between exclusive and normal cooperation with a primary still returns DDERR_SURFACEBUSY.
- Next, handle several separate locks on one surface.

# Session 46

- [ZSNES 1.51](compatibility.md#zsnes-151) is the first real program on DirectDraw 7. It exposed two bugs, both fixed: fullscreen windows that resize themselves, and programs that insist on video memory.
- All suites pass. The visible and activation suites first failed at the minimize step. Nine repeats each of the new and the previous version then passed, as did both suites. Lost focus is the likely cause but was not shown. The probe now prints the window state when this step fails.
- Next, handle display mode changes while a primary exists and several locks on one surface. A real game on DirectDraw 4 or 7 is still wanted.

# Session 45

- Closed [common game requests](compatibility.md#common-game-requests): mirrored and raster blits, creation options, and windowed drawing without a clipper.
- Passed the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel`.
- Still open for games: changing the display mode while a primary exists, several locks on one surface, surfaces over caller memory, and other raster operations.

# Session 44

- [Cave Story](compatibility.md#cave-story-1006) runs fullscreen and windowed without changes to LegacyMetal. 1,876 checked pictures matched exactly.
- A [search for similar projects](references.md#similar-projects) found mature Direct3D 9 and 8 work on Metal. Decide on reuse before starting Stage 2.
- Next, find a game that uses DirectDraw 4 or 7. Stock Wine tests need approval to install a Wine build.

# Session 43

- StarCraft runs through [Schnitzel's per-game option](schnitzel.md#using-the-reported-integration) in WineD3D and D3DMetal Pfannen.
- [DirectDraw 4 and 7](compatibility.md#directdraw-4-and-7) and surface versions 2, 3, 4 and 7 work in the probes. Rarely used methods remain open.
- Passed `make test`, the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel`.
- Stock Wine tests need a separate Wine build, which needs approval to install.

# Session 42

- LegacyMetal runs on [Schnitzel's engine](schnitzel.md), and Schnitzel's own launcher code started the StarCraft demo with it. The game reached the map and exited cleanly.
- `make component` builds a folder that Wine loads directly. Nothing is copied into the game or prefix. ddraw.dll now finds its own Unix library when loaded as a builtin and still uses legacymetal.dll beside a game.
- Passed `make test`, the three CrossOver suites, `make schnitzel-offscreen` and `make schnitzel` with ENGINE set, and both probes through the launcher.

# Session 41

- The host shows at most [one direct write per refresh](compatibility.md#skipped-pictures) and keeps only the newest. StarCraft's longest screen write fell from 29.2 ms to 0.12 ms. All suites passed.
- StarCraft uses a full processor core in its own loop. DirectDraw calls take 0.3% of its time. No further speed work is planned for this game.

# Session 40

- 32-bit DLLs build with SSE2 math and stack realignment. The hidden, visible and activation suites passed with that build on x86 and x64. DirectDraw's own code had no x87 math, so this prepares for Direct3D and changes no speed today.
- The x86 probe calls the DLL at every four-byte stack alignment and [passes](logs/sse/ddraw-i386.log). It cannot detect a missing safeguard on this host. A build without realignment also passed, because Rosetta does not fault on misaligned SSE memory operands. MinGW GCC 16.2 realigns by itself once SSE is on, so the flag documents the intent.

# Session 39

Direct screen writes skip the display refresh through bridge v8. The notes below also cover sessions 37 and 38.

[Picture shape](compatibility.md#picture-shape) is preserved in logical modes. StarCraft shows at 4:3 with black bars.

[Game startup calls](compatibility.md#game-startup-calls) passed on CrossOver x86 and x64. The [order of work](../PLAN.md#order-of-work) now follows real games.

- Passed `make test hosts test-ddraw`, `make windows`, `make crossover-offscreen`, `make crossover`, `make crossover-activation`, `tools/audit.sh` and `make progress check-progress`.
- [StarCraft shareware 1.01](compatibility.md#starcraft-shareware-101) runs from the title screen into a map and exits cleanly. 6,055 frames matched exactly.
- The game exposed wrong pointer positions in logical modes. The pointer is now confined to the mode's area.
- The first [visible x64 run](logs/shape/first-visible-attempt.log) failed once while waiting for a window to minimize. An immediate rerun passed, as did the same step on x86 and in the activation suite. The cause is unknown.
- [StarCraft call timing](compatibility.md#starcraft-call-timing) showed every screen write waiting for the display and slowing the game. Direct writes no longer wait. Flips still do.
- There is still no valid WineD3D comparison. The builtin window was black in a virtual desktop.
- The visible system cursor does not line up with a scaled logical mode. StarCraft draws its own.
- Vertical blank timing is simulated. It has the right rate and no fixed phase to the display. DDSCL_MULTITHREADED remains unsupported.
- [Bounded uploads](compatibility.md#bounded-source-uploads) from session 36 still copy the full source after GDI writes and flips. Improve this only if a game profile shows the cost. A game that writes outside its locked rectangle could show stale pixels.
- System-memory queries remain unsupported.
- Loss and restore remains partial. The AppKit-thread fallback and older macOS releases are untested.
- The exclusive slot is process-local. Borderless fullscreen preserves desktop resolution. Child windows are unsupported for fullscreen. Multiple monitors, physical mode changes and focus cycles entirely between DirectDraw calls remain open.
- Only the default adapter is exposed. The host supports one active window.
- Conversion to indexed destinations remains open.
- GetDC and ReleaseDC work on all five offscreen formats and the windowed primary client. Palette changes are picked up at DC acquisition. The builtin control accepted GetDC during an existing lock. The project rejects this to protect active pointers.
- Rebuild the PE and host together for bridge v9. The builtin destination key test left the primary unchanged. Project tests require matching pixels to change.

## Next game test

StarCraft shareware again. Play a full mission by hand and watch pointer feel, scrolling speed, sound, movies and switching apps. The full 1.16.1 game needs the owner's copy.

Game files stay in the disposable bottle and are never committed. Verification needs a visible window. Use the private-target host when another app may cover the game.
