# LegacyMetal

LegacyMetal brings legacy Windows graphics directly to Metal through Wine. The first DirectDraw 1 implementation supports a windowed, full-client stretch from a 32-bit system-memory surface. This is an early development build. Games, exclusive mode, other DirectDraw revisions, Direct3D and Glide still need work.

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

Keep the test windows visible. They temporarily stay on top, move, resize and close automatically. Expect red and green above blue and yellow. The first window uses the runner's builtin DirectDraw control. The next two exercise the original bridge directly. Two more use game-local ddraw.dll with verification enabled. The last x86 window runs an asynchronous upload stress test. The arm64 host is build-only for Wine until a compatible window adapter is verified.

The script prints a unique directory under /private/tmp. It contains the entire temporary bottle, module copies, probe executables and logs. To uninstall, quit the probes and move only that printed directory to Trash. There are no system-wide modules, registry overrides or changes to an existing bottle to undo. Local build outputs and optional review checkouts live in build/.

See [status](docs/status.md), [architecture](docs/architecture.md), [compatibility](docs/compatibility.md) and [the roadmap](PLAN.md).
