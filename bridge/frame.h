#pragma once
#include <stddef.h>
#include <stdint.h>

// Little-endian X8R8G8B8 rows follow the header in the same allocation.
enum { LM_FRAME_VERSION = 2, LM_BLIT = 1, LM_DETACH = 2, LM_MAX_DIM = 4096 };
typedef struct {
    uint32_t version, size, op, hwnd;
    uint32_t width, height, src_width, src_height;
    uint32_t offset, pitch, verify, reserved;
} Frame;
#ifdef __cplusplus
static_assert(sizeof(Frame)==48 && alignof(Frame)==4 && offsetof(Frame, offset)==32);
#else
_Static_assert(sizeof(Frame)==48 && _Alignof(Frame)==4 && offsetof(Frame, offset)==32, "frame ABI");
#endif

static inline int valid_frame(const Frame *f) {
    if (!f || f->version != LM_FRAME_VERSION || !f->hwnd || f->reserved || f->verify>1) return 0;
    if (f->op == LM_DETACH) return f->size == sizeof(Frame);
    if (f->op != LM_BLIT || !f->width || !f->height || !f->src_width || !f->src_height ||
        f->width > LM_MAX_DIM || f->height > LM_MAX_DIM ||
        f->src_width > LM_MAX_DIM || f->src_height > LM_MAX_DIM) return 0;
    return f->offset == sizeof(Frame) && f->pitch == f->src_width*4 &&
           f->size == f->offset + f->pitch*f->src_height;
}
