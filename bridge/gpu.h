#pragma once
#include "frame.h"

// Direct3D collects commands and hands them over in batches. A batch is this header and
// a run of commands, each with its own size. Everything is made of 32-bit fields, so 32
// and 64-bit programs share one layout. Pixel rows follow their command.
enum { LM_GPU_VERSION=0x39440001, LM_GPU_MAX_BATCH=256<<20 };
enum { GPU_CREATE=1, GPU_DESTROY, GPU_CLEAR, GPU_UPLOAD, GPU_READ, GPU_COPY, GPU_PRESENT, GPU_CLOSE };
enum { GPU_BGRA8=1, GPU_BGRX8, GPU_B5G6R5, GPU_BGR5A1, GPU_BGR5X1, GPU_BGR10A2, GPU_FORMAT_END };
enum { GPU_LINEAR=1, GPU_OPAQUE=2 }; // GpuCopy flags. Opaque sources read as alpha one.

typedef struct { uint32_t version, size, hwnd, verify; } GpuBatch;
typedef struct { uint32_t op, size; } GpuHead;
typedef struct { GpuHead head; uint32_t id, format, width, height; } GpuCreate;
typedef struct { GpuHead head; uint32_t id; } GpuDestroy;
typedef struct { GpuHead head; uint32_t id; Box box; float color[4]; } GpuClear;
typedef struct { GpuHead head; uint32_t id; Box box; uint32_t pitch; } GpuPixels; // Upload and read
typedef struct { GpuHead head; uint32_t source, target, flags; Box from, to; } GpuCopy;
// The client has width x height pixels. The picture goes to one box and the rest is black.
typedef struct { GpuHead head; uint32_t id, width, height, interval; Box from, to; } GpuPresent;
#ifdef __cplusplus
static_assert(sizeof(GpuBatch)==16 && sizeof(GpuCreate)==24 && sizeof(GpuClear)==44 && sizeof(GpuPixels)==32 &&
              sizeof(GpuCopy)==52 && sizeof(GpuPresent)==56);
#endif

static inline uint32_t gpu_pixel_bytes(uint32_t format) {
    return format==GPU_B5G6R5 || format==GPU_BGR5A1 || format==GPU_BGR5X1 ? 2 : 4;
}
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
                    c->width>LM_MAX_DIM || c->height>LM_MAX_DIM) return 0;
                break;
            }
            case GPU_DESTROY: if (head->size!=sizeof(GpuDestroy)) return 0; break;
            case GPU_CLEAR: if (head->size!=sizeof(GpuClear) || !gpu_box(((const GpuClear *)at)->box)) return 0; break;
            case GPU_UPLOAD: case GPU_READ: {
                const GpuPixels *p=(const GpuPixels *)at;
                if (head->size<sizeof *p || !gpu_box(p->box) || !p->pitch || p->pitch%4 || p->pitch>LM_MAX_DIM*16 ||
                    head->size!=sizeof *p+p->pitch*p->box.height) return 0;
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
                    !gpu_box(p->from) || !inside_box(p->to,p->width,p->height) || p->interval>4) return 0;
                break;
            }
            case GPU_CLOSE: if (head->size!=sizeof *head) return 0; break;
            default: return 0;
        }
        at+=head->size;
    }
    return 1;
}
