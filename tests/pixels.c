#include "../bridge/protocol.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    unsigned char mem[HEIGHT][WIDTH*4+7];
    for (int bytes = 2; bytes <= 4; bytes++) {
        for (int dir = -1; dir <= 1; dir += 2) {
            memset(mem, 0xcd, sizeof mem);
            uint32_t colors[] = {bytes == 2 ? 0xf800 : 0xff0000,
                                 bytes == 2 ? 0x7e0 : 0xff00,
                                 bytes == 2 ? 31 : 255,
                                 bytes == 2 ? 0xffe0 : 0xffff00};
            assert(paint(mem[dir<0 ? HEIGHT-1 : 0], dir*(int)sizeof mem[0],
                         bytes, colors[0], colors[1], colors[2]));
            for (int y=0; y<HEIGHT; y++) {
                unsigned char *row = mem[dir<0 ? HEIGHT-1-y : y];
                for (int x=0; x<WIDTH; x++) {
                    uint32_t sample = 0;
                    memcpy(&sample, row+x*bytes, bytes);
                    assert(sample == colors[(x>=53) + 2*(y>=48)]);
                }
                for (unsigned i=WIDTH*bytes; i<sizeof mem[0]; i++)
                    assert(row[i]==0xcd);
            }
        }
    }
    assert(!paint(mem, -1, 4, 1,2,4));
    assert(!paint(mem, 640, 4, 1,1,4));
    assert(!paint(mem, 640, 2, 65536,2,4));
    puts("PASS pixels, padding, signed pitch and invalid layouts");
}
