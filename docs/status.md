# Session 1

CrossOver stage 0 passed the diagnostic probe on x86 and x64. See [results and logs](compatibility.md). The temporary bottles were removed after collecting logs. No global installation was made.

- Passing integration command was `make all && tools/crossover.sh`, also available as `make crossover`. Local checks are `make test` and `tools/audit.sh`.
- [Expected failure](logs/next.log) from `make test-ddraw` reports the missing x86 project ddraw.dll. The green control used Wine's own implementation.
- Next, export DirectDrawCreate from a game-local x86 DLL. Check the loaded path with a native-only override in a fresh bottle, then verify IUnknown identity and balanced Release before implementing primary and offscreen surfaces. Generalize the diagnostic pattern check before accepting game pixels.
- Stock Wine and Schnitzel remain untested. Final display inspection, module tracing, frame capture, exclusive Flip and game tests are open.
