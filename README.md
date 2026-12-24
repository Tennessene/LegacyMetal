# LegacyMetal

LegacyMetal brings legacy Windows graphics directly to Metal through Wine. The first DirectDraw 1 implementation supports full and partial windowed updates, readable and writable primary client locks, XRGB32, BGR24, RGB555, RGB565 and 8-bit indexed offscreen scaling, explicit clip regions, fills and keyed copies to offscreen and windowed primary surfaces. Early DirectDraw 2 support shares the DirectDraw 1 device, surfaces and logical display mode. Games can enumerate the primary adapter, query the current display mode and enumerate runner modes. Offscreen surfaces support double and triple buffering. All five offscreen formats and the windowed primary client support GDI drawing. Exclusive DirectDraw modes use a borderless monitor-sized window and preserve the desktop resolution. Indexed primaries redraw on palette edits. Windowed RGB blits retain their original colors. This is an early development build. Games, other DirectDraw revisions, Direct3D and Glide still need work.

<!-- progress:start -->
## Implementation progress

**71.39% weighted** · 195 of 299 required subtasks complete

| Milestone | Weight | Completed | Progress |
| --- | ---: | ---: | ---: |
| 0. Host | 8% | 17/28 | 60.7% |
| 1. DirectDraw | 20% | 90/93 | 96.8% |
| 2. D3D9 and 9Ex | 21% | 32/38 | 84.2% |
| 3. D3D8 | 10% | 15/15 | 100.0% |
| 4. Early Direct3D | 13% | 17/24 | 70.8% |
| 5. Glide | 12% | 24/28 | 85.7% |
| 6. Coverage | 6% | 0/18 | 0.0% |
| 7. Scaling and release | 10% | 0/55 | 0.0% |

Each milestone counts completed required tasks equally. Overall progress uses estimated complexity weights. Partial work gets no credit. Optional experiments are listed separately.

**Last recorded tests**

- Passed · native, hosts, export, control, metal32, metal64, ddraw-i386, ddraw-x86_64, async, crossover, crossover-offscreen, crossover-activation, schnitzel, schnitzel-offscreen, stock-offscreen, stock-activation, stock, crossover-d3d9, stock-d3d9, schnitzel-d3d9, stock-d3d9-offscreen, schnitzel-d3d9-offscreen, crossover-d3d9-offscreen, stock-d3d8-offscreen, crossover-d3d8-offscreen, schnitzel-d3d8-offscreen, crossover-d3d8, stock-d3d8, schnitzel-d3d8, stock-d3d7-offscreen, crossover-d3d7-offscreen, schnitzel-d3d7-offscreen, crossover-d3d7, stock-d3d7, schnitzel-d3d7, stock-d3dold-offscreen, crossover-d3dold-offscreen, schnitzel-d3dold-offscreen, crossover-d3dold, stock-d3dold, schnitzel-d3dold, stock-glide-offscreen, crossover-glide-offscreen, schnitzel-glide-offscreen, crossover-glide, stock-glide, schnitzel-glide, schnitzel-component-offscreen

Session 73 merged the brightness curve of DirectDraw and put the three Glide DLLs into the component folder for Schnitzel. Every hidden probe passes from that folder on Schnitzel's engine. Glide needs placeholder files in a Pfanne, which Schnitzel adds on its branch legacymetal. The Unreal Tournament demo of 1999 plays through Glide there, also from the app. The hidden suites of Direct3D 8, Direct3D 9 and Glide passed again on the three engines. The white glare in TrackMania's highest level is the game's own effect, since CrossOver's Direct3D shows the same. Most of the rarer parts of Glide are built, among them smoothed edges and texture files. Direct3D 1 to 3 have depth pictures behind viewports. DirectDraw can pack plain pictures into compressed textures. Direct3D 9 meets its exit tests on CrossOver and Schnitzel's engine. Texture updates and event queries of Direct3D 9 behave as on CrossOver's own.

Run `make dashboard` for the live [local dashboard](http://127.0.0.1:8765/). See [task data](progress.json) and [test evidence](docs/compatibility.md).
<!-- progress:end -->

## Run on an Apple silicon Mac

Use a graphical login with GPU access, Apple command line tools, both MinGW-w64 GCC and G++ targets, Rosetta and CrossOver 26.3 in Applications. See [the tested versions](docs/environment.md).

```sh
make test           # pixel tests, Metal clear and offscreen MSL stretch
make windows        # x86 and x64 probes, DirectDraw and Wine PE DLLs
make test-ddraw     # x86 export check
make hosts          # Intel and arm64 Mach-O builds
make crossover      # fresh bottle, Stage 0 regression and Stage 1 tests
tools/audit.sh      # direct dependencies and exports
```

For unattended pixel tests, run `make crossover-offscreen`. A separate test host renders into private Metal textures using a hidden window. It checks x86 and x64 DirectDraw pixels and asynchronous x86 readback without requesting a drawable. Run `make crossover` with the screen awake to verify actual presentation and asynchronous submission.

Run `make crossover-activation` for Win32 focus changes with private Metal targets. It opens a fullscreen probe and a short-lived helper process on each guest architecture. Activation is checked through Win32 and pixels are read back before composition. This command cannot verify drawable presentation.

Build the DirectDraw DLL and Metal host together. Stage 1 now uses bridge version 5. Keep the test windows visible. They temporarily stay on top, move, resize and close automatically. Expect red and green above blue and yellow. The first window uses the runner's builtin DirectDraw control. The next two exercise the original bridge directly. Two more use game-local ddraw.dll with verification enabled. Look for a white cross over the junction of the four color regions in the DirectDraw tests. The last x86 window runs an asynchronous upload stress test. The arm64 host is build-only for Wine until a compatible window adapter is verified.

The script prints a unique directory under /private/tmp. It contains the entire temporary bottle, module copies, probe executables and logs. To uninstall, quit the probes and move only that printed directory to Trash. There are no system-wide modules, registry overrides or changes to an existing bottle to undo. Local build outputs and optional review checkouts live in build/.

See [status](docs/status.md), [architecture](docs/architecture.md), [compatibility](docs/compatibility.md) and [the roadmap](PLAN.md).

## Maintaining progress

The dashboard needs only Python 3 and Make. Run `make dashboard` and open [localhost](http://127.0.0.1:8765/). It polls every five seconds and serves only the dashboard and progress data. Stop it with Ctrl+C.

Edit `progress.json` when scope or evidence changes. Each required task has the same value within its stage. Multiply each completed fraction by the stage weight and sum before rounding. Weights are planning estimates, independent of elapsed time. Select a stage for its complexity rationale.

`make test`, `make hosts`, `make test-ddraw`, `make crossover-offscreen`, `make crossover-activation` and `make crossover` record exit results and regenerate this page. Results describe the last recorded runs. The visible CrossOver harness records each probe separately and leaves skipped probes untested. The independent offscreen run checks both guest builds and asynchronous x86. The dashboard’s Needs retest filter identifies excluded tasks and the named check each requires. A successful suite can restore previously verified credit, but cannot mark a new task done. Only mark a task done after reviewing evidence. Use `make progress check-progress` to regenerate and validate manually. GitHub Actions also regenerates the section on relevant main branch pushes.
