# Direct3D 9 plan

Decided on December 22, 2026. LegacyMetal gets its own Direct3D 9, built on the bridge, window handling and test setup that DirectDraw already uses. It borrows code and ideas from open source where the license allows it.

## Why not adopt a whole project

- [mtld3d](https://github.com/athei/mtld3d) states that an x86_64 Wine cannot load it. CrossOver 26.3 and Schnitzel's engine are x86_64.
- [jdrly/d9mt](https://github.com/jdrly/d9mt) runs on CrossOver 26.3, but replaces the engine's winemetal, which breaks DXMT games on the same engine. It needs macOS 26 and Metal 4, and by its own description has run three games.
- Direct3D 8, early Direct3D and DirectDraw have to share surfaces and one device here. None of the projects covers that.

## What may be borrowed

Read from each project's license files on December 22, 2026. Check the notice of every single file again before copying it.

| Project | License | Use |
| --- | --- | --- |
| [mtld3d](https://github.com/athei/mtld3d) c25b6c50 | zlib | Port its shader translator to C++. It parses shader models 1 to 3 and the fixed-function pipeline and writes Metal shader source. Its tests list the expected output |
| [DXVK](https://github.com/doitsujin/dxvk) d3d9 | zlib | State, format and capability tables, and answers to unusual calls |
| [jdrly/d9mt](https://github.com/jdrly/d9mt) 5cb1047a, except bridge/ | zlib, with parts from DXVK | Shader reference tests, fixes for real games, Metal pitfalls |
| [dxbc-spirv](https://github.com/doitsujin/dxbc-spirv) 2ecf5bc9 | MIT | A second shader parser to compare against |
| d9mt bridge/, [DXMT](https://github.com/3Shain/dxmt), [dxmt9](https://github.com/dfdgsdfg/dxmt9), Wine | LGPL 2.1 or later | Read for behavior only. Copying would put LGPL terms on our library |
| [neo773/d9mt](https://github.com/neo773/d9mt) and d9mt-v2, [dx9mt](https://github.com/theodorechapman/dx9mt) | No license found | Do not copy |

Borrowed zlib and MIT code keeps its copyright notice, is marked as changed, and is listed with its commit in references.md and in a notices file. Its license text ships with every release. The rule that rendering goes through our own path stays. Borrowed source is compiled into LegacyMetal, and nothing is handed to another graphics layer at run time.

## Order of work

Each step ends with a probe that fails first, then passes on CrossOver, stock Wine and Schnitzel's engine.

1. d3d9.dll with Direct3DCreate9, adapter queries, capabilities and a device that clears and presents. Reuse the DirectDraw window, fullscreen and picture confirmation code. Done in session 56, see the [results](compatibility.md#direct3d-9-device).
2. A colored and then a textured triangle with the fixed-function pipeline. This needs vertex buffers, declarations, textures and the first Metal pipelines. Done in session 57, see the [results](compatibility.md#direct3d-9-triangles-and-textures).
3. The ported shader translator, checked against the source project's own tests and against pictures. Done in session 58 against pictures and against Wine's own Direct3D 9, see the [results](compatibility.md#direct3d-9-shaders). mtld3d's own tests are Rust and compare text of a different layout, so they were not run.
4. Render states, depth, render targets, dynamic locks, Reset and lost devices. Done in session 62 together with lighting, multisampling, depth textures, threads and 9Ex, see the [results and gaps](compatibility.md#direct3d-9-the-rest-of-stage-2).
5. Halo: Combat Evolved runs. Next a game that uses the fixed-function pipeline, then TrackMania Nations Forever. See the notes in [PLAN.md](../PLAN.md).

## Open questions

- Draws go to Metal in batches. A draw with unchanged state costs about 0.7 microseconds. Measure again with a real game's state changes.
- LegacyMetal still has no license of its own. zlib or MIT would fit the borrowed code. This has to be decided before a release.
