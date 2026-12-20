# LegacyMetal

Stage 0 proves direct Metal presentation from a Windows process under CrossOver. The test DLL exposes one diagnostic call. There is no game-ready DirectDraw, Direct3D or Glide implementation yet.

## Run on an Apple silicon Mac

Use a local graphical login with GPU access, Apple command line tools, both MinGW-w64 GCC targets, Rosetta and CrossOver 26.3 in Applications. See [the tested versions](docs/environment.md).

```sh
make test           # portable pixel checks and native GPU clear/readback
make windows        # Windows probes and Wine PE modules
make crossover      # build all, create a temporary bottle, run three windows
tools/audit.sh      # list direct dependencies and bridge exports
make test-ddraw     # expected to fail until the first project DirectDraw DLL exists
```

Keep the windows visible. Each moves and resizes, then closes automatically. Expect red and green above blue and yellow. The left band covers 53 of 160 source columns and the upper band covers 48 of 120 rows. The first window uses the runner's builtin DirectDraw control. The next two load LegacyMetal directly. Each requires 30 confirmed presentations with exact drawable pixels over at least two sizes.

The script prints a unique directory under /private/tmp. It contains the entire temporary bottle, module copies, probe executables and logs. To uninstall, quit the probes and move only that printed directory to Trash. There are no system-wide modules, registry overrides or changes to an existing bottle to undo. Local build outputs and optional review checkouts live in build/.

See [status](docs/status.md), [architecture](docs/architecture.md), [compatibility](docs/compatibility.md) and [the roadmap](PLAN.md).
