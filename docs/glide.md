# Glide plan

Written on December 23, 2026. Glide 2 (glide2x.dll, 32-bit) is [built](#glide-2-as-built) and runs its first game. [Glide 3](#glide-3-as-built) is built and runs its first game on CrossOver. The [early glide.dll](#early-glide-as-built) is built and passes its probe, but no game has used it.

## Glide 2, as built

- `pe/glide/card.h` holds the state, texture memory, drawing and the frame buffer, `shared.inc` the functions that both versions have and `exports2.inc` the rest, `shader.h` turns the units into ps_2_0, `textures.h` has sizes and formats. `tools/glide_exports.py` writes the list of names.
- All 53 functions that the game imports have the same names and the same places in the list as in the DLL it was linked with. Those places also show that the original has nine more names than the published header. Which ones is a guess, see the end of `exports2.inc`.
- The picture has a window of its own over the program's, without focus and open to the pointer. Changing the program's window, as Direct3D does, made Unreal Tournament stop drawing after one picture.
- The device is of the newer kind of Direct3D 9 (Ex), which is never lost, because Glide knows no lost device.
- A lock for writing reads the picture first, which waits for the graphics card. A game that does this often could be slow.

Written to the log as unsupported, and not built:

- Blending with the color before fog together with a factor that depends on the picture's color, and drawing into the aux buffer, which the manual does not allow.
- Compressed textures through ConvertAndDownloadRle, counted pixels, film functions and guTexCreateColorMipMap. Apart from the counters, no description of them was found.
- In Glide 3, fog by a coordinate of its own and palettes with alpha.

Dithering does nothing, since pictures have 8 bits for each color. A program sees a Voodoo2 with two texture chips of 4 MB. The list below is the plan from before, which the code follows except where this section says otherwise.

## Rarer parts, as built

Since session 73, in all three versions as far as they have them. [Hidden probes](logs/glide/rare-parts.log) check each one on the three engines. No game was seen to use them.

- **Smoothed edges.** A rim of one pixel outside the shape, where alpha runs out to zero. Programs blend by it, as the [manual](https://www.gamers.org/dEngine/xf3D/glide/glideref.htm) asks. It says that such lines are fatter, but not how wide the rim is, so one pixel is a choice. With grEnable in Glide 3, strips and fans get it on their outside only.
- **A depth test against the bias.** The manual describes it: the bias is compared, and the pixel's own depth is written. When both are needed, each triangle reads the depth buffer first, which is slow.
- **Blending with the color before fog**, in two steps for each triangle. The manual has no words for it, so its name stands for the rule.
- **Alpha without color** in clears, and locks and reads of the alpha plane. Depth and alpha share memory, so an aux lock shows alpha while depth is off and alpha is written.
- **Fog on written pixels**, by the constant alpha or by a table over their depth. That a Z-buffer holds 65535/w there is an assumption.
- **Packed pixels** (RLE16) for grLfbWriteRegion, and guEncodeRLE16. The manual names a count and a color. That runs go on over rows is an assumption.
- **Other byte orders** for written pixels. The header only names the two switches, so their effect is an assumption.
- **Texture files** (3df). The lines and pixels follow the [TexUS document](https://users.cg.tuwien.ac.at/wimmer/view3dx/TEXUS.html). The layout of their color tables is an assumption. A file whose size does not fit exactly is refused. No real file was at hand.

## Early Glide, as built

- `glide.dll` is the Glide before 2.3. It is Glide 2 with `exports1.inc`: grSstOpen, which has no window, grSstPassthruMode, and an older way to the frame buffer.
- Programs get pointers there and use them between grLfbBegin and grLfbEnd. The pointers stay the same as long as the picture is open, and show the current picture after every begin. What a program wrote is drawn at the end.
- Such writes pass the clip window, color key, alpha and depth test and blending, unless grLfbBypassMode turns that off. The same path now serves locks and regions of Glide 2 and 3 that ask for it.
- The rules come from 3dfx's [porting guide to 2.3](https://www.gamers.org/dEngine/xf3D/glide/gpguide.htm) and [reference manual of 2.2](https://www.gamers.org/dEngine/xf3D/glide/glideref.htm). Neither lists the arguments of grSstOpen or grSstPassthruMode. Theirs are from memory, and only the size of the first, 24 bytes, was seen elsewhere.
- No list of names of a real glide.dll was compared, so an old function could be missing. A game would show that, since it would not start.
- The size of the record for grGlideGetState is unknown. The program's record only gets 8 bytes, and the state stays inside.
- A program sees a first Voodoo with two texture chips.

## Glide 3, as built

- `exports3.inc` has its functions and `vertices3.h` turns vertices of any layout into those of Glide 2. Everything behind that is the same code.
- The numbers come from the header of the released Glide 3. The headers in `build/reference` are an older draft, whose numbers for grGet differ, and there grSstWinClose takes no context.
- Levels and shapes are powers of two there, both units share their tables, textures can be mirrored, and vertices can come before the division by w.
- A part that a layout leaves out gets white, w 1, or the coordinates of the unit before. The header does not say what the cards did.
- Not built, besides what Glide 2 misses: fog by a coordinate of its own, palettes with alpha and other extensions. grGetString names no extension, so programs should not ask for them.
- A start without a size (GR_RESOLUTION_NONE) fails, as on a Voodoo2. Slave Zero found a mode of size 0 before.
- With LEGACYMETAL_TRACE=1 every new way to color pixels is written to the log, for both versions.
- The sizes of memory, revisions and limits are those of a Voodoo2. A game that wants a Voodoo3 or larger textures may not like that.

## The first game

The Unreal Tournament demo, version 348, from 1999. Its GlideDrv.dll imports these functions of glide2x.dll. Build them first:

- Start and end: grGlideInit, grGlideShutdown, grGlideGetVersion, grErrorSetCallback, grSstQueryBoards, grSstQueryHardware, grSstSelect, grSstWinOpen, grSstWinClose, grSstScreenWidth, grSstScreenHeight, grHints
- Pictures: grBufferClear, grBufferSwap, grBufferNumPending, grLfbLock, grLfbUnlock, grLfbReadRegion, grGammaCorrectionValue, grDitherMode
- Drawing: grDrawPolygonVertexList, grDrawPlanarPolygonVertexList
- States: grAlphaBlendFunction, grAlphaCombine, grAlphaTestFunction, grAlphaTestReferenceValue, grChromakeyMode, grChromakeyValue, grColorCombine, grColorMask, grConstantColorValue, grDepthBiasLevel, grDepthBufferFunction, grDepthBufferMode, grDepthMask, grFogColorValue, grFogMode, grFogTable, guAlphaSource, guColorCombineFunction, guFogTableIndexToW
- Textures: grTexCalcMemRequired, grTexClampMode, grTexCombine, grTexDownloadMipMapLevel, grTexDownloadMipMapLevelPartial, grTexDownloadTable, grTexFilterMode, grTexLodBiasValue, grTexMaxAddress, grTexMinAddress, grTexMipMapMode, grTexSource, guTexCombineFunction

A game that links to a function which is missing does not start, so every function of Glide 2 needs an export, even if it only logs that it is not built.

## How it fits in

- `pe/glide/glide2x.cpp` on the core of Direct3D 9, compiled in as in d3d8.dll and ddraw.dll. No new code on the Metal side is expected at first.
- Exports carry a leading underscore and the size of their arguments, as in `_grSstWinOpen@28`. The other DLLs are built with `--kill-at`, this one must not be. Check the names with objdump.
- Every combination of combine units, chroma key and fog becomes a small ps_2_0 shader, put together as tokens and kept by its key. The units compute factor times (other minus local) plus local or its alpha, for color and alpha apart, which the stages of Direct3D cannot do in general. The units of the two texture chips work the same way, and chip 1 feeds chip 0.
- Glide iterates colors, s/w, t/w and 1/w in a straight line over the screen. So vertices go out with rhw 1, these values as texture coordinates, and the shader divides by 1/w itself. Otherwise colors would be corrected for perspective, which the cards did not do.
- Vertices are 60 bytes: x, y, z, r, g, b, ooz, a, oow, then s/w, t/w and 1/w for two chips. Colors run from 0 to 255 and texture coordinates from 0 to 256 along the longer side.
- Pixel centers lie half a pixel apart from Direct3D 9. Many programs add 786432 (3 times 2 to the 18th) to positions to round them, which the cards ignored.
- The origin can be the lower left corner.
- Depth: with a Z-buffer, ooz/65535 and the same compare functions. With a W-buffer, store 1/w and turn the comparison around, which keeps precision far away. Clear values of a W-buffer are small floats with 4 bits of exponent and 12 of mantissa. A bias of n is a factor of 2 to the n/4096 there.
- Fog comes from a table of 64 steps over w, where w of step i is 2 to the (3 + i/4 rounded down), divided by 8 minus i modulo 4. Between steps it is interpolated. It can come from the vertex alpha instead.
- Texture memory is an array of 4 MB for each of two chips, with addresses that the program manages. Textures of the core are made from it when they are drawn with, kept by address, size, shape and format, and made again after a write that touches them, or a new palette or NCC table.
- The program sees two pictures of its own, front and back, that change places at grBufferSwap. The front one is copied to the display. So reading the front, drawing on it and keeping the back work as on the cards. Aux and alpha buffers come later.
- Locks of the frame buffer give a copy in memory with 16 or 32 bits and, for 16 bits, rows of 2048 bytes. After a write lock only the pixels that differ from before are drawn back, because the cards took single pixels.
- grSstWinOpen takes over the display, so the picture uses the fullscreen path of the core, in a window of its own.
- grCullMode, grClipWindow, lines, points and state records belong to the same file.

## Tests

- A probe like the others, `tests/windows/glide/probe.c` with `tools/glide.sh`, hidden and visible on the three engines: clears, triangles, colors in a straight line under perspective, every combine function and factor, chroma key, alpha test, blending, both kinds of depth and bias, fog, all texture formats with palettes and NCC, two chips, mip levels, clamping, writes over a texture in use, reads and writes of the frame buffer, both origins, and swaps.
- Wine has no Glide, so there is no control run. The owner allows dgVoodoo2 as a reference for the whole project. It is not downloaded, and it may not run under these engines. The game's own Direct3D and software renderers show the same places.
- The exit test in [PLAN.md](../PLAN.md) asks for textured triangles, blending with two chips, round trips of the frame buffer and swaps for each interface, and a Windows Glide game.

## Sources

The names, numbers and layouts come from [3dfx's published headers](https://github.com/sezero/glide). They were read for facts about the interface. No code of 3dfx is used, and its license was not checked for that.
