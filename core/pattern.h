#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum { WIDTH = 160, HEIGHT = 120 };

/* Top-left origin. The short left and top bands make orientation observable. */
static inline unsigned quadrant(unsigned x, unsigned y) {
    return (x >= WIDTH / 3) + 2 * (y >= HEIGHT * 2 / 5);
}

static inline int paint(void *top, int32_t pitch, unsigned bytes,
                        uint32_t r, uint32_t g, uint32_t b) {
    int64_t stride = pitch < 0 ? -(int64_t)pitch : pitch;
    if (!top || bytes < 2 || bytes > 4 || stride < WIDTH * bytes ||
        stride > PTRDIFF_MAX / HEIGHT || !r || !g || !b ||
        (r & g) || (g & b) || (b & r) || ((uint64_t)(r|g|b) >> (8*bytes)))
        return 0;
    uint32_t colors[] = {r, g, b, r|g};
    for (int y = 0; y < HEIGHT; y++) {
        uint8_t *row = (uint8_t *)top + (ptrdiff_t)y * pitch;
        for (int x = 0; x < WIDTH; x++) {
            uint32_t c = colors[quadrant(x,y)];
            for (unsigned i = 0; i < bytes; i++)
                row[x*bytes+i] = (uint8_t)(c >> (8*i));
        }
    }
    return 1;
}
