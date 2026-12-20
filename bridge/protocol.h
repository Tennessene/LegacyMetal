#pragma once
#include "../core/pattern.h"

enum { LM_VERSION = 1, LM_CHECK = 1, LM_PRESENT, LM_CLOSE };
typedef struct {
    uint32_t version, size, op, hwnd;
    uint32_t width, height, nonce, reply;
    uint32_t pixels[HEIGHT][WIDTH];
} Request;
typedef char check_layout[sizeof(Request) == 32 + WIDTH*HEIGHT*4 ? 1 : -1];

static inline void init_request(Request *req) {
    memset(req, 0, sizeof(*req));
    req->version = LM_VERSION;
    req->size = sizeof(*req);
    req->op = LM_CHECK;
    req->nonce = 0x13572468;
    paint(req->pixels, WIDTH*4, 4, 0xff0000, 0xff00, 0xff);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            req->pixels[y][x] |= 0xff000000;
}
