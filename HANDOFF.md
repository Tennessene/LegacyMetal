# LegacyMetal handoff for Claude Code

Continue **Stage 1, DirectDraw**, starting with a one-pixel update to an offscreen surface. Prioritize 32-bit x86 games, correctness and performance. Keep the working x64 and Stage 0 paths passing. The user wants implementation and verification to continue when they say “continue.”

This snapshot follows [session 35, commit 11d88af](https://github.com/Tennessene/LegacyMetal/commit/11d88af) on `main` in the private [Tennessene/LegacyMetal](https://github.com/Tennessene/LegacyMetal) repository. The original Mac checkout is at `/Users/anstonsorensen/Documents/LegacyMetal`. Use the checkout you are in. Newer repository state takes precedence over this snapshot.

## First five minutes

1. Run `git status -sb` and `git log -5 --oneline`. Preserve unrelated local edits. Avoid simultaneous edits from multiple coding agents.
2. Read [AGENTS.md](AGENTS.md), [PLAN.md](PLAN.md) including “CPU architectures and the Wine bridge”, and [docs/status.md](docs/status.md) before changing code. Check [progress.json](progress.json) for current tasks and test states.
3. Read the upload reuse and GDI sections in [docs/architecture.md](docs/architecture.md) and the [latest compatibility evidence](docs/compatibility.md#indexed-duplicates-and-primary-readback). The [README](README.md) covers prerequisites and building.
4. Start with the regression below unless newer status notes supersede it. Keep the first implementation small enough to validate on both guest architectures.

## Constraints and user preferences

- Build a Windows DirectX 1–9 era and Glide runtime for macOS through Wine or CrossOver. Every supported rendering path must go directly to Metal through LegacyMetal. No forwarding through newer D3D, DXGI, WineD3D, DXVK, Vulkan, MoltenVK, OpenGL, DXMT or D3DMetal. CPU surface work and a separate builtin control run are allowed.
- Use only disposable prefixes and bottles. Leave installed runners, game bottles, global overrides, DXMT for D3D10/11 and D3DMetal 4 for D3D12 untouched. Do not launch a real game for this next step. Original StarCraft is a future candidate.
- Tell the user promptly if macOS privacy, permissions or another security restriction limits the work. Report the blocked action and impact. Avoid broad permission changes.
- The user may be playing Minecraft. Visible tests move windows and take focus. A locked display, fullscreen app or focus switch can interfere with presentation and activation tests. Check logs and retry failed preconditions. A failure alone cannot identify its cause. Hidden tests do not prove visible presentation. Avoid performance comparisons under competing GPU load.
- The user previously authorized routine commits and pushes to this private repository. Respect current instructions and repository permissions. Inspect the staged diff, use a normal push, and verify CI. Never force-push or include unrelated files.

## What is working

At session 35, all 12 recorded checks passed. [GitHub CI](https://github.com/Tennessene/LegacyMetal/actions/runs/50721032133) passed for the baseline. These are historical results. Re-run affected checks after edits.

| Scope | Verified baseline |
| --- | --- |
| Overall | 14.73% weighted, 51 of 270 required subtasks complete |
| Stage 0 host | 12/28, 42.9%. Working x86 and x64 diagnostic bridge. Other runners and architectures remain open. |
| Stage 1 DirectDraw | 39/69, 56.5%. Another 18 partial, 9 pending and 3 untested. |
| Visible CrossOver | 58 full presentations and 26 partial updates per guest in the DirectDraw probes. Stage 0 has separate 30-frame probes. |

DirectDraw 1 and 2 share device identity and state. Tested paths include locks, keyed blits, overlapping copies, clipping, fills, stretch, XRGB32, BGR24, RGB555, RGB565, indexed palettes, GDI, duplicates, enumeration of existing surfaces, flip chains, logical fullscreen and focus recovery. Scope varies by format. Both device interfaces and Surface 1 remain partial. DirectDraw 4/7, Surface 2/3/4/7, broader loss and restore, a 2D game and exit checks on stock Wine, CrossOver and Schnitzel remain open. Later stages cover D3D9/9Ex, D3D8, early Direct3D, Glide, coverage and release.

## Runtime map

- [pe/ddraw/ddraw.cpp](pe/ddraw/ddraw.cpp) implements Windows COM objects. Start with `SurfacePixels`, `dirty`, `stamp`, `Lock`, `ReleaseDC`, `copy`, `presentRect` and `swapStorage`. Duplicates share storage, GDI mapping and content stamps. They have separate descriptors, keys and palette attachments. Flip rotates storage.
- [bridge/frame.h](bridge/frame.h) defines the Stage 1 v5 frame and validation. [bridge/pe.c](bridge/pe.c), [bridge/protocol.h](bridge/protocol.h) and [bridge/macdrv.h](bridge/macdrv.h) cover dispatch, diagnostics and Wine integration. Keep fixed-width fields, validated lengths and offsets. Version layout changes and rebuild both sides together.
- [metal/host.mm](metal/host.mm) contains dispatch and native tests. [metal/frame.inc](metal/frame.inc) contains MSL, three upload slots, retained client textures, readback and encoding. Respect in-flight command buffer ownership. One submitting thread and one active window are assumed.
- CrossOver 26.3 on Apple silicon currently runs the x86 guest through WoW64 or the x64 guest through x64 dispatch to an x86_64 Mach-O host under Rosetta. Select host architecture by runner process. An ARM64 build alone does not prove native ARM64 Wine execution. Keep FEX and CrossArch runner choices independent of graphics APIs. ARM64EC is an optional x64 experiment gated by profiling. Keep the ordinary x86 and x64 frontends.

## Next experiment — bounded source uploads

A partial destination update already exists as `LM_PATCH`. The gap is a **full-client draw from a source with only a small change**. Today a writable lock, fill, copy or DC release invalidates the entire source stamp. Even a one-pixel change can force a full upload.

1. Extend `test_reuse` in [primary.c](tests/windows/ddraw_flip/primary.c). Present a known XRGB32 source, repeat unchanged, then lock and write one interior pixel and present the entire source again. Repeat through a duplicate. Check exact full-client output and record upload bytes before changing the runtime. A read-only lock must preserve reuse.
2. Consider storing a conservative dirty region and prior version on shared storage. Only apply a bounded update when the host has a valid matching base version, dimensions and format. Preserve untouched pixels and avoid overwriting in-flight storage. Fall back to a full upload when the base is unavailable, the write extent is unknown or the update cannot be applied safely. Keep changes pending across failed submissions.
3. Test disjoint writes, a subsequent unchanged draw, a different source, palette-only edits, readback, resize, reset and flip. Preserve the latest readback fix. A synchronous read retains the reusable full upload and a client texture. Resize uses that texture to preserve the old intersection and clear newly exposed pixels.
4. Add specific assertions to [tools/crossover.sh](tools/crossover.sh) for upload sizes and pixel values. Update exact frame counts only for intentional extra draws. Check both guest ABIs, asynchronous operation and Stage 0. Report byte savings separately from measured frame-time improvements.

[Session 35 logs](docs/logs/indexed-duplicates/) show a useful baseline. A 13×5 indexed source after primary readback uploads 1,024 palette bytes when only the palette changes. After GDI writes it uploads 1,089 bytes including 65 indices. Use distinct palette colors for exact GDI index tests. The [builtin duplicate control](docs/logs/duplicates/control.log) exhibited independent pixels. LegacyMetal explicitly tests shared writes.

## Build and verify on the Mac

Run from the repository root. Use separate invocations so a failure is visible. The CrossOver script creates a fresh directory under `/private/tmp/LegacyMetal.XXXXXXXX` with its own `CX_BOTTLE_PATH`. Keep the printed path for evidence. Run the visible and focus-changing suites sequentially.

```sh
make -j2 test hosts test-ddraw
make -j2 windows
make crossover-offscreen
make crossover
make crossover-activation
tools/audit.sh
```

- The offscreen suite uses a hidden window and private Metal textures. The regular suite requires an awake, unlocked display. Activation uses real focus transfers with private Metal targets.
- Check the local DLL, host architecture, exact pixels, HRESULTs, presentation timestamps where applicable and successful drain. Preserve useful failure and passing logs under `docs/logs/` before removing only your own disposable test directories. Scripts under ignored `build/` are local conveniences and may be absent on another checkout.
- If a runner or tool is missing, document the gap and continue independent checks. Do not infer game compatibility or speedups from synthetic probes.

## Close each coding session

1. Update [docs/status.md](docs/status.md) with passing commands, failures, evidence, remaining gaps and the next smallest test. Synchronize [PLAN.md](PLAN.md) and reconcile its required subtasks with [progress.json](progress.json).
2. Update the session summary in `progress.json`. The test wrappers record outcomes automatically. Only mark fully verified tasks done with evidence and a passing named check where available. Keep optional experiments outside required counts. Never edit percentages or the generated README block manually.
3. Run `make progress check-progress` and `git diff --check`. Review the generated README, progress data, evidence and staged files. Include the updated progress data and generated README in the commit. Verify the push and CI before reporting success.
4. Use `make dashboard` if [the local dashboard](http://127.0.0.1:8765/) is offline. It refreshes independently of the graphics runtime. Report actual changes and remaining uncertainties even when the percentage stays flat.
