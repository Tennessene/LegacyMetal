# Session 3

The [overlap failure](logs/offscreen/before.log) is resolved. CrossOver's builtin x86 control and the game-local x86 and x64 DLLs passed the [offscreen tests](compatibility.md#offscreen-copies). Both Stage 0 probes and the asynchronous x86 run passed. Temporary bottles were removed.

- Last successful integration command was `make hosts test-ddraw crossover`. The progress checks passed with `make progress check-progress`.
- The [live dashboard](http://127.0.0.1:8765/) runs with `make dashboard`. Update [progress.json](../progress.json) each session. The weighted percentages describe implementation scope, with no credit for partial features.
- Current gap — surface SetColorKey and GetColorKey, keyed Blt and keyed BltFast are unsupported. Next, use the x86 control to compare a two-color sprite copied over a contrasting fill. Test the key boundaries and verify that transparent pixels preserve the destination.
- Remaining work includes general clipping and stretch, formats, other COM revisions, loss and restore, exclusive Flip, GDI, games, and other runners. Native ARM64 Wine needs a verified window adapter. See [runner boundaries](architecture.md#runner-boundaries).
