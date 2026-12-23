#pragma once
#include <stddef.h>
#include <stdint.h>

// XRGB32, padded RGB555/RGB565/BGR24 or indexed rows follow the header.
// Indexed frames end with 256 four-byte RGB and flag entries. All rectangles are half-open.
// LM_BLIT scales the entire source to dest, or to the client when dest is zero, and
// clears the rest of the client to black. LM_PATCH uses clipped boxes.
// LM_SHAPE carries src_width boxes, the parts of the client where the picture is visible.
// None means all of it.
// LM_READ returns the requested client box in tightly packed rows.
// LM_PICTURE is LM_BLIT without pixels. The offset names a texture of Direct3D instead, which has them.
// LM_GAMMA sets the brightness curve for every later LM_BLIT, 256 steps of 16 bits for each color. src_width turns it on.
enum { LM_FRAME_VERSION=11, LM_BLIT=1, LM_DETACH=2, LM_PATCH=3, LM_READ=4, LM_RESET_PRIMARY=5, LM_SUSPEND_VIEW=6, LM_SHAPE=7, LM_PICTURE=8, LM_GAMMA=9, LM_RAMP_BYTES=1536, LM_MAX_SHAPE=256, LM_MAX_DIM=4096 };
enum { LM_XRGB32=0, LM_INDEX8=1, LM_RGB555=2, LM_RGB565=3, LM_BGR24=4, LM_FORMAT_COUNT=5, LM_PALETTE_BYTES=1024 };
typedef struct {
    uint32_t x, y, width, height;
} Box;
enum { LM_SOURCE_KEY=1, LM_DEST_KEY=2 };
typedef struct {
    uint32_t flags, low, high, destLow, destHigh;
} FrameKeys;
typedef struct {
    uint32_t version, size, op, hwnd;
    uint32_t width, height, src_width, src_height;
    uint32_t offset, pitch, verify, format;
    Box source, dest;
    FrameKeys keys;
    // A zero stamp disables upload reuse. Two words preserve four-byte ABI alignment.
    uint32_t stampLo, stampHi;
    // Every pixel outside dirty matches the content stamped base. A zero base
    // means the write extent is unknown. LM_BLIT is the only consumer.
    uint32_t baseLo, baseHi;
    Box dirty;
    // Nonzero for a flip, which follows the display refresh. Direct writes to a
    // visible surface never waited for it, so they replace the pending picture.
    uint32_t paced;
} Frame;
#ifdef __cplusplus
static_assert(sizeof(Frame)==136 && alignof(Frame)==4 && offsetof(Frame, source)==48);
#else
_Static_assert(sizeof(Frame)==136 && _Alignof(Frame)==4 && offsetof(Frame, source)==48, "frame ABI");
#endif

static inline uint32_t pixel_bytes(uint32_t format) {
    return format==LM_XRGB32 ? 4 : format==LM_INDEX8 ? 1 : format==LM_BGR24 ? 3 : 2;
}

static inline uint32_t row_pitch(uint32_t format,uint32_t width) {
    if (format==LM_BGR24) return (width*3+7u)&~7u;
    return format==LM_XRGB32 ? width*4 : ((width+3u)&~3u)*pixel_bytes(format);
}

static inline int inside_box(Box b, uint32_t width, uint32_t height) {
    return b.width && b.height && b.x<width && b.y<height &&
           b.width<=width-b.x && b.height<=height-b.y;
}

// The largest centered box with the shape a mode had on a monitor. Pixels are square
// except in 320x200 and 640x400, which filled a 4:3 screen.
static inline Box picture_box(uint32_t mode_width,uint32_t mode_height,uint32_t width,uint32_t height) {
    uint32_t across=mode_width, down=mode_height;
    if (across<=640 && across*10==down*16) { across=4; down=3; }
    Box b={0,0,width,height};
    if (width*down>height*across) b.width=(height*across+down/2)/down;
    else b.height=(width*down+across/2)/across;
    if (!b.width) b.width=1;
    if (!b.height) b.height=1;
    b.x=(width-b.width)/2;
    b.y=(height-b.height)/2;
    return b;
}

// Record a write of unknown extent.
static inline void touch_all(Frame *f) {
    f->stampLo=f->stampHi=f->baseLo=f->baseHi=0;
}

// Record a write confined to box, which must lie inside the source. Writes since
// the last stamp accumulate into one bounding box. An unknown write stays unknown
// until the frame is stamped again.
static inline void touch_box(Frame *f,Box box) {
    if (f->stampLo || f->stampHi) {
        f->baseLo=f->stampLo;
        f->baseHi=f->stampHi;
        f->stampLo=f->stampHi=0;
        f->dirty=box;
    } else if (f->baseLo || f->baseHi) {
        uint32_t right=f->dirty.x+f->dirty.width, bottom=f->dirty.y+f->dirty.height;
        if (box.x+box.width>right) right=box.x+box.width;
        if (box.y+box.height>bottom) bottom=box.y+box.height;
        if (box.x<f->dirty.x) f->dirty.x=box.x;
        if (box.y<f->dirty.y) f->dirty.y=box.y;
        f->dirty.width=right-f->dirty.x;
        f->dirty.height=bottom-f->dirty.y;
    }
}

static inline int valid_frame(const Frame *f) {
    if (!f || f->version != LM_FRAME_VERSION || !f->hwnd || f->format>=LM_FORMAT_COUNT || f->verify>1 || f->paced>1) return 0;
    if (f->op!=LM_PATCH && f->keys.flags) return 0;
    const int indexed = f->format==LM_INDEX8;
    if (f->op == LM_DETACH || f->op == LM_RESET_PRIMARY || f->op == LM_SUSPEND_VIEW)
        return f->format==LM_XRGB32 && f->size == sizeof(Frame);
    if (f->op == LM_GAMMA) return f->format==LM_XRGB32 && f->src_width<=1 && f->size == sizeof(Frame)+LM_RAMP_BYTES;
    if (f->op == LM_SHAPE) {
        const Box *boxes = (const Box *)(f+1);
        if (f->format || !f->width || !f->height || f->width>LM_MAX_DIM || f->height>LM_MAX_DIM ||
            f->src_width>LM_MAX_SHAPE || f->size != sizeof(Frame)+f->src_width*sizeof(Box)) return 0;
        for (uint32_t i=0;i<f->src_width;i++) if (!inside_box(boxes[i],f->width,f->height)) return 0;
        return 1;
    }
    const int whole = !(f->dest.x | f->dest.y | f->dest.width | f->dest.height);
    if (!f->width || !f->height || !f->src_width || !f->src_height ||
        f->width>LM_MAX_DIM || f->height>LM_MAX_DIM ||
        f->src_width>LM_MAX_DIM || f->src_height>LM_MAX_DIM) return 0;
    if (f->op==LM_PICTURE)
        return (f->format==LM_XRGB32 || f->format==LM_RGB555 || f->format==LM_RGB565) && f->size==sizeof(Frame) && f->offset && !(f->offset>>31) &&
               !(f->stampLo | f->stampHi | f->baseLo | f->baseHi) && (whole || inside_box(f->dest,f->width,f->height));
    if (
        f->offset!=sizeof(Frame) || f->pitch!=row_pitch(f->format,f->src_width) ||
        f->size!=f->offset+f->pitch*f->src_height+(indexed ? LM_PALETTE_BYTES : 0)) return 0;
    if (f->op==LM_BLIT)
        return (whole || inside_box(f->dest,f->width,f->height)) && (!(f->baseLo || f->baseHi) ||
               ((f->stampLo || f->stampHi) && inside_box(f->dirty,f->src_width,f->src_height)));
    if (!inside_box(f->dest,f->width,f->height)) return 0;
    if (f->op==LM_READ)
        return f->format==LM_XRGB32 && f->dest.width==f->src_width && f->dest.height==f->src_height;
    if (f->keys.flags & ~(LM_SOURCE_KEY|LM_DEST_KEY)) return 0;
    if ((f->keys.flags & LM_SOURCE_KEY) && f->keys.low>f->keys.high) return 0;
    if ((f->keys.flags & LM_DEST_KEY) && f->keys.destLow>f->keys.destHigh) return 0;
    return f->op==LM_PATCH && inside_box(f->source,f->src_width,f->src_height);
}
