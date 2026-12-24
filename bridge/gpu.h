#pragma once
#include "frame.h"

// Direct3D collects commands and hands them over in batches. A batch is this header and
// a run of commands, each with its own size. Everything is made of 32-bit fields, so 32
// and 64-bit programs share one layout. Pixel rows follow their command.
enum { LM_GPU_VERSION=0x39440014, LM_GPU_MAX_BATCH=256<<20 };
enum { GPU_CREATE=1, GPU_DESTROY, GPU_CLEAR, GPU_UPLOAD, GPU_READ, GPU_COPY, GPU_PRESENT, GPU_CLOSE, GPU_BUFFER, GPU_WRITE, GPU_DRAW, GPU_SHADER, GPU_CONSTANTS, GPU_CLEAR_DEPTH, GPU_MIPS, GPU_COUNT, GPU_COUNTED, GPU_LIGHTING, GPU_GAMMA, GPU_PROCESS, GPU_WORLDS, GPU_FETCH };
enum { GPU_COUNT_BEGIN=1, GPU_COUNT_END=2, GPU_COUNT_TIME=3, GPU_COUNT_EVENT=4 }; // The last two note when, and whether, the work so far is done
enum { GPU_FLAT_TEXTURE=2, GPU_CUBE=3, GPU_VOLUME=4, GPU_SHADOW=5 }; // Kinds of textures, numbered as in shaders. A shadow map compares its depth.
// Every "level" below holds the mip level in its low byte, and above it the cube face or the
// slice of a volume.
enum { GPU_BGRA8=1, GPU_BGRX8, GPU_B5G6R5, GPU_BGR5A1, GPU_BGR5X1, GPU_BGR10A2,
       GPU_RGBA8, GPU_RGBX8, GPU_RG16, GPU_RGBA16, GPU_R16F, GPU_RG16F, GPU_RGBA16F, GPU_R32F, GPU_RG32F, GPU_RGBA32F, // The last color to draw into
       GPU_DEPTH, GPU_DEPTH_STENCIL,
       GPU_BGRA4, GPU_BGRX4, GPU_A8, GPU_L8, GPU_LA8, GPU_L16, GPU_RG8S, GPU_RGBA8S, GPU_RG16S, GPU_RGB10A2, GPU_RGBA16S,
       GPU_P8, GPU_A8P8, GPU_D16, GPU_D32, GPU_A1, GPU_L6V5U5, GPU_L8V8U8, // Only in the memory of the program. They are converted on the way.
       GPU_BC1, GPU_BC2, GPU_BC3, GPU_BC4, GPU_BC5, GPU_FORMAT_END };
enum { GPU_PLAIN=0x100 }; // Plus the bytes of a pixel: formats that never leave the memory of the program
enum { GPU_DISCARD=1, GPU_APPEND=2 }; // GpuWrite. Nothing is needed any more, or nothing in use is touched.
enum { GPU_LINEAR=1, GPU_OPAQUE=2 }; // GpuCopy flags. Opaque sources read as alpha one.

typedef struct { uint32_t version, size, hwnd, verify; } GpuBatch;
typedef struct { uint32_t op, size; } GpuHead;
typedef struct { GpuHead head; uint32_t id, format, width, height, levels, kind, depth, samples; } GpuCreate; // Samples for each pixel, usually 1
typedef struct { GpuHead head; uint32_t id; } GpuMips; // Fill all levels from the first
typedef struct { GpuHead head; uint32_t id; } GpuDestroy;
typedef struct { GpuHead head; uint32_t on; uint16_t ramp[3][256]; } GpuGamma; // For every later picture
typedef struct { GpuHead head; uint32_t id, what; } GpuCount; // Count the pixels that pass from begin to end
typedef struct { GpuHead head; uint32_t id, ready, pixels, high; } GpuCounted; // The last three are the reply. A time is in nanoseconds and needs both words.
typedef struct { GpuHead head; uint32_t id, level; Box box; float color[4]; } GpuClear;
typedef struct { GpuHead head; uint32_t id, level; Box box; uint32_t pitch; } GpuPixels; // Upload and read
typedef struct { GpuHead head; uint32_t source, sourceLevel, target, targetLevel, flags; Box from, to; } GpuCopy;
// The client has width x height pixels. The picture goes to one box and the rest is black.
typedef struct { GpuHead head; uint32_t id, width, height, interval; Box from, to; uint32_t linear; } GpuPresent; // Linear pictures turn into sRGB
typedef struct { GpuHead head; uint32_t id, size; } GpuBuffer;
typedef struct { GpuHead head; uint32_t id, offset, size, mode; } GpuWrite; // Padded bytes follow

// One draw with all the state it needs, in Direct3D's own numbers. Buffer zero means the
// vertices or indices that follow the command, vertices first, each padded to four bytes.
enum { GPU_STREAMS=16, GPU_ELEMENTS=18, GPU_STAGES=8, GPU_SAMPLERS=16, GPU_ALL_SAMPLERS=20 }; // The last four belong to vertex shaders
enum { GPU_FLOATS=0, GPU_INTEGERS, GPU_FLAGS }; // GpuConstants kinds. Flags are words of bits.
enum { GPU_FLOAT_ROWS=8192, GPU_INTEGER_ROWS=2048, GPU_FLAG_WORDS=64 }; // Hardware has 256, 16 and 16 bits. The rest is for shaders made for the processor.
enum { GPU_PRETRANSFORMED=1, GPU_FLAT=2, GPU_ADD_SPECULAR=4, GPU_FOG=8, GPU_FOG_W=16, GPU_FOG_TABLE=5, GPU_FOG_VERTEX=7 };
// GpuFixed flags. The two last are where the fog modes begin, two bits each.
enum { GPU_LIT=1<<9, GPU_NORMALIZE=1<<10, GPU_LOCAL_VIEWER=1<<11, GPU_RANGE_FOG=1<<12, GPU_LIT_SPECULAR=1<<13,
       GPU_SOURCES=14, // Where diffuse, ambient, specular and emissive come from, two bits each: the material or a vertex color
       GPU_PLANES=22, // Number of clip planes, three bits
       GPU_POINT_SPRITE=1<<25, GPU_POINT_SCALE=1<<26, GPU_LIGHTING_USED=1<<27,
       GPU_BLEND=28 }; // Three bits: how many world matrices are blended, or five to move between two shapes
#define GPU_STIPPLE (1u<<30) // In borders: triangles only cover the pixels of a pattern
#define GPU_STIPPLE_ALPHA (1u<<31) // In borders: as many pixels as alpha says
#define GPU_BLEND_INDEXED (1u<<31) // Each vertex names its matrices
enum { GPU_TWEEN=5, GPU_WORLD_COUNT=256 };
// Bits of a coordinate above the set. Its source as in D3DTSS_TCI, how many values a transform leaves, and whether the last one divides.
// The last bit says that alpha marks the visible texels of a texture with a color key, whose other texels are zero.
enum { GPU_COORD_SOURCE=10, GPU_COORD_COUNT=13, GPU_COORD_DIVIDE=1<<16, GPU_COORD_KEYED=1<<17 };
typedef struct { uint32_t buffer, offset, stride, step; } GpuStream; // Step is zero for a new vertex each time, or how many copies share one
typedef struct { uint32_t stream, offset, type, usage; } GpuElement; // Usage index in the second byte
typedef struct { uint32_t id, sampler; } GpuSampled; // Sampler bits are listed at gpu_sampler
typedef struct {
    uint32_t flags, alphaTest; // A compare function, or zero
    // Operation, then arguments 1, 2 and 0, a byte each. Operation 1 ends the chain.
    uint32_t color[GPU_STAGES], alpha[GPU_STAGES];
    uint32_t coord[GPU_STAGES]; // Texture coordinate set, 256 when the stage samples, 512 to write to TEMP
    uint32_t masked; // Only some samples of each pixel are drawn
    uint32_t borders; // A bit for each sampler whose border has a color that Metal does not know, then the two ways to leave out pixels
} GpuFixed;
typedef struct {
    float transform[16], factor[4], origin[2], half[2], size[2], alphaRef, pointSize, bias[GPU_SAMPLERS], constant[GPU_STAGES][4],
          bump[GPU_STAGES][4], light[GPU_STAGES][2], // Bump matrix by rows, then luminance scale and offset
          fogColor[4], fog[4], eyeDepth[4], depthBias[4]; // Fog start, end and density. One bias, then the sample mask as bits.
} GpuUniforms;
// What only some fixed-function draws need. It stays until it is changed. Everything is in view space, except for
// the clip planes, which are in clip space.
typedef struct {
    float diffuse[4], specular[4], ambient[4], position[4], // The range comes after the position
          direction[4], fade[4], cone[4]; // Falloff after the direction. Attenuation and D3DLIGHTTYPE. Cosines of both half angles, then one for the old way to fade
} GpuLight;
typedef struct {
    GpuHead head;
    float view[16], normal[3][4], textures[GPU_STAGES][16], ambient[4],
          materialDiffuse[4], materialAmbient[4], materialSpecular[4], materialEmissive[4],
          power, lights, tween, spare, points[4], pointScale[4], // Smallest and largest point and the height of the viewport, then three factors
          planes[6][4], borders[GPU_ALL_SAMPLERS][4];
    uint32_t stipple[32]; // Rows of 32 pixels, the left one in the highest bit
    GpuLight light[8];
} GpuLighting;
typedef struct { GpuHead head; uint32_t first, count; } GpuWorlds; // World matrices for blended vertices follow. They stay until they are changed.
typedef struct { GpuHead head; uint32_t id, pixel; } GpuShader; // Bytecode follows
// Shader constants stay until they are changed. Rows of four words follow, or one word.
typedef struct { GpuHead head; uint32_t pixel, kind, first, count; } GpuConstants;
typedef struct { uint32_t id, level; } GpuPlace;
typedef struct {
    uint32_t test, write, compare, stencil;
    uint32_t front[4], back[4]; // Compare, then what to do on stencil fail, depth fail and pass
    uint32_t readMask, writeMask, reference;
    float slope;
} GpuDepth;
typedef struct { GpuHead head; uint32_t id, flags; Box box; float depth; uint32_t stencil; } GpuClearDepth; // Flags 1 depth, 2 stencil
typedef struct {
    GpuHead head;
    uint32_t vertexShader, pixelShader; // Zero for the fixed pipeline
    GpuPlace targets[4], depth; // Zero for none
    uint32_t srgb; // Encode colors on the way into the targets
    uint32_t primitive, first, count, copies; // count is in primitives
    int32_t base;
    uint32_t indices, indexBytes, vertexBytes, inlineIndexBytes;
    float viewport[6];
    Box scissor;
    uint32_t cull, fill, blend[7], masks[4]; // Enable, then source, target, operation for color and alpha
    GpuDepth depthState;
    float blendFactor[4];
    GpuStream streams[GPU_STREAMS];
    uint32_t elementCount;
    GpuElement elements[GPU_ELEMENTS];
    GpuSampled textures[GPU_ALL_SAMPLERS];
    GpuFixed fixed;
    GpuUniforms uniforms;
} GpuDraw;
// Run only the vertex side of a draw. Each output of each vertex is four floats, and the reply follows the command.
// The place comes before it is divided and moved to the screen.
enum { GPU_OUTPUTS=16 };
// With a target buffer nothing comes back. Metal writes the values there itself, as floats or as colors.
typedef struct { uint32_t offset, type, output, screen, fog; } GpuStored; // Divided and moved to the screen, and the output for the fourth value, plus one
typedef struct {
    GpuDraw draw;
    uint32_t outputs, usages[GPU_OUTPUTS]; // Usages as in GpuElement
    uint32_t target, start, stride, stores; // The first byte to write
    GpuStored stored[GPU_OUTPUTS];
    float screen[6]; // Left, top, half the width and height, nearest depth and its range
} GpuProcess;
typedef struct { GpuHead head; uint32_t id, size; } GpuFetch; // The bytes of a buffer follow as the reply
#ifdef __cplusplus
static_assert(sizeof(GpuBatch)==16 && sizeof(GpuCreate)==40 && sizeof(GpuClear)==48 && sizeof(GpuPixels)==36 &&
              sizeof(GpuCopy)==60 && sizeof(GpuPresent)==60 && sizeof(GpuFixed)==112 && sizeof(GpuUniforms)==560 &&
              sizeof(GpuDraw)==1648 && sizeof(GpuProcess)==2076 && sizeof(GpuLighting)==2200);
#endif
// Three bits for each address mode, two for each of the magnify, minify and mip filters,
// four for the largest level, five for anisotropy two for the border
// color and one to decode sRGB.
static inline uint32_t gpu_sampler(uint32_t u, uint32_t v, uint32_t w, uint32_t mag, uint32_t min, uint32_t mip,
                                   uint32_t level, uint32_t anisotropy, uint32_t border, uint32_t srgb) {
    return u | v<<3 | w<<6 | mag<<9 | min<<11 | mip<<13 | level<<15 | anisotropy<<19 | border<<24 | srgb<<26;
}
static inline uint32_t gpu_vertices(uint32_t primitive, uint32_t count) {
    switch (primitive) {
        case 1: return count;
        case 2: return count*2;
        case 3: return count+1;
        case 4: return count*3;
        default: return count+2;
    }
}

// Bytes of a pixel, or of a block of 4x4 pixels.
static inline int gpu_drawable(uint32_t format) { return format>=GPU_BGRA8 && format<=GPU_RGBA32F; }
static inline int gpu_blocks(uint32_t format) { return format<GPU_FORMAT_END && format>=GPU_BC1; }
static inline uint32_t gpu_pixel_bytes(uint32_t format) {
    if (format>GPU_PLAIN) return format-GPU_PLAIN;
    switch (format) {
        case GPU_BGRA8: case GPU_BGRX8: case GPU_BGR10A2: case GPU_RGBA8: case GPU_RGBX8: case GPU_RG16: case GPU_RG16F: case GPU_R32F:
        case GPU_DEPTH: case GPU_DEPTH_STENCIL: case GPU_RGBA8S: case GPU_RG16S: case GPU_RGB10A2: case GPU_D32: case GPU_L8V8U8: return 4;
        case GPU_RGBA16: case GPU_RGBA16F: case GPU_RG32F: case GPU_RGBA16S: return 8;
        case GPU_RGBA32F: return 16;
        case GPU_A8: case GPU_L8: case GPU_P8: case GPU_A1: return 1;
        case GPU_BC1: case GPU_BC4: return 8;
        case GPU_BC2: case GPU_BC3: case GPU_BC5: return 16;
        default: return 2;
    }
}
// Rows are padded to four bytes, as Direct3D hands them out.
static inline uint32_t gpu_row(uint32_t format, uint32_t width) {
    if (format==GPU_A1) return ((width+7)/8+3)&~3u; // Eight pixels in a byte, the first in the highest bit
    return ((gpu_blocks(format) ? (width+3)/4 : width)*gpu_pixel_bytes(format)+3)&~3u;
}
static inline uint32_t gpu_rows(uint32_t format, uint32_t height) { return gpu_blocks(format) ? (height+3)/4 : height; }
static inline int gpu_box(Box b) {
    return b.width && b.height && b.x<LM_MAX_DIM && b.y<LM_MAX_DIM && b.width<=LM_MAX_DIM-b.x && b.height<=LM_MAX_DIM-b.y;
}
// Check the structure of a whole batch before running any of it. Sizes against actual
// textures are checked when a command runs.
static inline int valid_batch(const GpuBatch *batch) {
    if (!batch || batch->version!=LM_GPU_VERSION || batch->size<sizeof *batch || batch->size>LM_GPU_MAX_BATCH ||
        batch->size%4 || batch->verify>1) return 0;
    const uint8_t *at=(const uint8_t *)(batch+1), *end=(const uint8_t *)batch+batch->size;
    while (at<end) {
        const GpuHead *head=(const GpuHead *)at;
        const uint32_t room=(uint32_t)(end-at);
        if (room<sizeof *head || head->size<sizeof *head || head->size%4 || head->size>room) return 0;
        switch (head->op) {
            case GPU_CREATE: {
                const GpuCreate *c=(const GpuCreate *)at;
                if (head->size!=sizeof *c || !c->id || !c->format || c->format>=GPU_FORMAT_END || !c->width || !c->height ||
                    c->width>LM_MAX_DIM || c->height>LM_MAX_DIM || !c->levels || c->levels>13 ||
                    !((c->width|c->height|c->depth)>>(c->levels-1)) || c->kind<GPU_FLAT_TEXTURE || c->kind>GPU_SHADOW || !c->depth ||
                    c->depth>2048 || (c->kind!=GPU_VOLUME && c->depth!=1) || (c->kind==GPU_CUBE && c->width!=c->height) || (c->samples!=1 && c->samples!=2 && c->samples!=4) ||
                    (c->samples>1 && (c->levels>1 || c->kind!=GPU_FLAT_TEXTURE || c->format>GPU_DEPTH_STENCIL))) return 0;
                break;
            }
            case GPU_MIPS: if (head->size!=sizeof(GpuMips)) return 0; break;
            case GPU_DESTROY: if (head->size!=sizeof(GpuDestroy)) return 0; break;
            case GPU_CLEAR: if (head->size!=sizeof(GpuClear) || !gpu_box(((const GpuClear *)at)->box)) return 0; break;
            case GPU_CLEAR_DEPTH: {
                const GpuClearDepth *c=(const GpuClearDepth *)at;
                if (head->size!=sizeof *c || !gpu_box(c->box) || !c->flags || c->flags>3) return 0;
                break;
            }
            case GPU_UPLOAD: case GPU_READ: {
                const GpuPixels *p=(const GpuPixels *)at;
                if (head->size<sizeof *p || !gpu_box(p->box) || !p->pitch || p->pitch%4 || p->pitch>LM_MAX_DIM*16 ||
                    (head->size-sizeof *p)%p->pitch || (head->size-sizeof *p)/p->pitch>p->box.height ||
                    (head->size-sizeof *p)/p->pitch<(p->box.height+3)/4) return 0; // The rest depends on the format
                break;
            }
            case GPU_COPY: {
                const GpuCopy *c=(const GpuCopy *)at;
                if (head->size!=sizeof *c || !gpu_box(c->from) || !gpu_box(c->to) || c->flags>3) return 0;
                break;
            }
            case GPU_PRESENT: {
                const GpuPresent *p=(const GpuPresent *)at;
                if (head->size!=sizeof *p || !batch->hwnd || !p->width || !p->height || p->width>LM_MAX_DIM || p->height>LM_MAX_DIM ||
                    !gpu_box(p->from) || !inside_box(p->to,p->width,p->height) || p->interval>4 || p->linear>1) return 0;
                break;
            }
            case GPU_BUFFER: {
                const GpuBuffer *b=(const GpuBuffer *)at;
                if (head->size!=sizeof *b || !b->id || !b->size || b->size>LM_GPU_MAX_BATCH) return 0;
                break;
            }
            case GPU_WRITE: {
                const GpuWrite *w=(const GpuWrite *)at;
                if (head->size<sizeof *w || !w->size || w->size>head->size-sizeof *w || ((w->size+3)&~3u)!=head->size-sizeof *w ||
                    w->mode>GPU_APPEND) return 0;
                break;
            }
            case GPU_DRAW: {
                const GpuDraw *d=(const GpuDraw *)at;
                if (head->size<sizeof *d || d->vertexBytes%4 || d->inlineIndexBytes%4 || d->vertexBytes>head->size-sizeof *d ||
                    d->inlineIndexBytes!=head->size-sizeof *d-d->vertexBytes || !d->primitive || d->primitive>6 ||
                    !d->count || d->count>1u<<24 || !d->copies || d->copies>1u<<20 || (d->indexBytes && d->indexBytes!=2 && d->indexBytes!=4) ||
                    d->elementCount>GPU_ELEMENTS || !gpu_box(d->scissor) || !(d->viewport[2]>0) || !(d->viewport[3]>0)) return 0;
                for (uint32_t i=0;i<d->elementCount;i++) {
                    const GpuElement *e=d->elements+i;
                    if (e->stream>=GPU_STREAMS || e->type>16) return 0;
                }
                break;
            }
            case GPU_PROCESS: {
                const GpuProcess *p=(const GpuProcess *)at;
                const GpuDraw *d=&p->draw;
                if (head->size<sizeof *p || !p->outputs || p->outputs>GPU_OUTPUTS || d->vertexBytes || d->indexBytes || d->primitive!=1 || !d->count ||
                    d->count>1u<<20 || head->size!=sizeof *p+(p->target ? 0 : d->count*p->outputs*16) ||
                    p->stores>GPU_OUTPUTS || (p->target && (!p->stores || !p->stride || p->stride%4 || p->start%4)) || d->elementCount>GPU_ELEMENTS) return 0;
                for (uint32_t i=0;i<d->elementCount;i++) if (d->elements[i].stream>=GPU_STREAMS || d->elements[i].type>16) return 0;
                for (uint32_t i=0;i<p->stores;i++) {
                    const GpuStored *s=p->stored+i;
                    if (s->offset%4 || s->type>4 || s->offset>=p->stride || p->stride-s->offset<(s->type==4 ? 4 : s->type*4+4) || s->output>=p->outputs || s->fog>p->outputs) return 0;
                }
                break;
            }
            case GPU_FETCH: {
                const GpuFetch *f=(const GpuFetch *)at;
                if (head->size<sizeof *f || !f->size || f->size>head->size-sizeof *f || ((f->size+3)&~3u)!=head->size-sizeof *f) return 0;
                break;
            }
            case GPU_SHADER: {
                const GpuShader *s=(const GpuShader *)at;
                if (head->size<=sizeof *s || !s->id || s->pixel>1) return 0;
                break;
            }
            case GPU_CONSTANTS: {
                const GpuConstants *c=(const GpuConstants *)at;
                if (head->size<sizeof *c || c->pixel>1 || c->kind>GPU_FLAGS) return 0;
                const uint32_t most=c->kind==GPU_FLOATS ? GPU_FLOAT_ROWS : c->kind==GPU_INTEGERS ? GPU_INTEGER_ROWS : GPU_FLAG_WORDS;
                if (!c->count || c->first>=most || c->count>most-c->first ||
                    head->size!=sizeof *c+c->count*(c->kind==GPU_FLAGS ? 4 : 16)) return 0;
                break;
            }
            case GPU_COUNT: {
                const GpuCount *c=(const GpuCount *)at;
                if (head->size!=sizeof *c || !c->id || c->what<GPU_COUNT_BEGIN || c->what>GPU_COUNT_EVENT) return 0;
                break;
            }
            case GPU_WORLDS: {
                const GpuWorlds *w=(const GpuWorlds *)at;
                if (head->size<sizeof *w || !w->count || w->first>=GPU_WORLD_COUNT || w->count>GPU_WORLD_COUNT-w->first || head->size!=sizeof *w+w->count*64) return 0;
                break;
            }
            case GPU_LIGHTING: if (head->size!=sizeof(GpuLighting) || !(((const GpuLighting *)at)->lights>=0 && ((const GpuLighting *)at)->lights<=8)) return 0; break;
            case GPU_GAMMA: if (head->size!=sizeof(GpuGamma)) return 0; break;
            case GPU_COUNTED: if (head->size!=sizeof(GpuCounted)) return 0; break;
            case GPU_CLOSE: if (head->size!=sizeof *head) return 0; break;
            default: return 0;
        }
        at+=head->size;
    }
    return 1;
}
