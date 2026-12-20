#pragma once
#include <stddef.h>
#include <stdint.h>

// Little-endian X8R8G8B8 rows follow the header. All rectangles are half-open.
// LM_BLIT scales the entire source to the client. LM_PATCH uses clipped boxes.
// LM_READ returns the requested client box in tightly packed rows.
enum { LM_FRAME_VERSION=3, LM_BLIT=1, LM_DETACH=2, LM_PATCH=3, LM_READ=4, LM_MAX_DIM=4096 };
typedef struct {
    uint32_t x, y, width, height;
} Box;
typedef struct {
    uint32_t version, size, op, hwnd;
    uint32_t width, height, src_width, src_height;
    uint32_t offset, pitch, verify, reserved;
    Box source, dest;
} Frame;
#ifdef __cplusplus
static_assert(sizeof(Frame)==80 && alignof(Frame)==4 && offsetof(Frame, source)==48);
#else
_Static_assert(sizeof(Frame)==80 && _Alignof(Frame)==4 && offsetof(Frame, source)==48, "frame ABI");
#endif

static inline int inside_box(Box b, uint32_t width, uint32_t height) {
    return b.width && b.height && b.x<width && b.y<height &&
           b.width<=width-b.x && b.height<=height-b.y;
}

static inline int valid_frame(const Frame *f) {
    if (!f || f->version != LM_FRAME_VERSION || !f->hwnd || f->reserved || f->verify>1) return 0;
    if (f->op == LM_DETACH) return f->size == sizeof(Frame);
    if (!f->width || !f->height || !f->src_width || !f->src_height ||
        f->width>LM_MAX_DIM || f->height>LM_MAX_DIM ||
        f->src_width>LM_MAX_DIM || f->src_height>LM_MAX_DIM ||
        f->offset!=sizeof(Frame) || f->pitch!=f->src_width*4 ||
        f->size!=f->offset+f->pitch*f->src_height) return 0;
    if (f->op==LM_BLIT) return 1;
    if (!inside_box(f->dest,f->width,f->height)) return 0;
    if (f->op==LM_READ)
        return f->dest.width==f->src_width && f->dest.height==f->src_height;
    return f->op==LM_PATCH && inside_box(f->source,f->src_width,f->src_height);
}
