#pragma once
// Texture memory of the cards: sizes, places of the levels and the formats.
#include <algorithm>
#include <cstring>
#include "values.h"

// Level 0 has 256 pixels along its longer side, level 8 has one. Shapes go from 8 to 1 over 1 to 1 (3) to 1 to 8.
inline int levelWidth(int level,int shape) { const int side=256>>level; return shape<=3 ? side : std::max(side>>(shape-3),1); }
inline int levelHeight(int level,int shape) { const int side=256>>level; return shape>=3 ? side : std::max(side>>(3-shape),1); }
inline int texelBytes(int format) { return format>=8 ? 2 : 1; }
inline bool holds(uint32_t evenOdd,int level) { return evenOdd>>(level&1)&1; }
inline uint32_t levelBytes(int level,int shape,int format) { return uint32_t(levelWidth(level,shape)*levelHeight(level,shape)*texelBytes(format)); }
// From the start of a texture to one of its levels, or its size for the level after the last
inline uint32_t levelOffset(int largest,int level,int shape,int format,uint32_t evenOdd) {
    uint32_t at=0;
    for (int i=largest;i<level;i++) if (holds(evenOdd,i)) at+=levelBytes(i,shape,format);
    return at;
}
inline bool sound(int small,int large,int shape,int format) {
    return large>=0 && small>=large && small<LEVELS && shape>=0 && shape<=6 && format>=0 && format<=TEX_AP88 && format!=6 && format!=7;
}

struct Tables {
    uint32_t palette[256]{};
    uint32_t ncc[2][12]{};
};
inline uint32_t wide(uint32_t v,int bits) { // Repeats the bits to fill a byte
    v<<=8-bits;
    for (int n=bits;n<8;n*=2) v|=v>>n;
    return v;
}
inline uint32_t argb(uint32_t a,uint32_t r,uint32_t g,uint32_t b) { return a<<24|r<<16|g<<8|b; }
inline uint32_t nccColor(const uint32_t *table,int v) {
    const int y=table[v>>6&3]>>(v>>4&3)*8&255;
    const uint32_t i=table[4+(v>>2&3)], q=table[8+(v&3)];
    const auto part=[&](int at) {
        const auto side=[&](uint32_t n) { const int s=n>>at&511; return s&256 ? s-512 : s; };
        return uint32_t(std::clamp(y+side(i)+side(q),0,255));
    };
    return argb(255,part(18),part(9),part(0));
}
inline uint32_t texel(const uint8_t *p,int format,const Tables &t,const uint32_t *ncc) {
    const uint32_t v=format>=8 ? p[0]|p[1]<<8 : p[0], low=v&255, high=v>>8;
    const auto small=[&] { return argb(0,wide(low>>5,3),wide(low>>2&7,3),wide(low&3,2)); };
    switch (format) {
        case TEX_332: return 0xff000000|small();
        case TEX_YIQ: return nccColor(ncc,low);
        case TEX_A8: return argb(low,low,low,low);
        case TEX_I8: return argb(255,low,low,low);
        case TEX_AI44: { const uint32_t i=wide(low&15,4); return argb(wide(low>>4,4),i,i,i); }
        case TEX_P8: return 0xff000000|t.palette[low];
        case TEX_8332: return high<<24|small();
        case TEX_AYIQ: return high<<24|(nccColor(ncc,low)&0xffffff);
        case TEX_565: return argb(255,wide(v>>11,5),wide(v>>5&63,6),wide(v&31,5));
        case TEX_1555: return argb(v>>15 ? 255 : 0,wide(v>>10&31,5),wide(v>>5&31,5),wide(v&31,5));
        case TEX_4444: return argb(wide(v>>12,4),wide(v>>8&15,4),wide(v>>4&15,4),wide(v&15,4));
        case TEX_AI88: return argb(high,low,low,low);
        case TEX_AP88: return high<<24|(t.palette[low]&0xffffff);
    }
    return 0;
}
