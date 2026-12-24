#pragma once
// Programs of Glide 3 describe their vertices themselves. They are turned into those of Glide 2 here.

enum { P_XY=1, P_Z, P_W, P_Q, P_FOG, P_ALPHA=0x10, P_COLOR=0x20, P_PACKED=0x30, P_ST0=0x40, P_ST1, P_Q0=0x50, P_Q1 };
enum { DRAW_POINTS, DRAW_LINE_STRIP, DRAW_LINES, DRAW_POLYGON, DRAW_STRIP, DRAW_FAN, DRAW_TRIANGLES, DRAW_STRIP_ON, DRAW_FAN_ON };

namespace {
struct Layout {
    enum Part { XY, Z, W, Q, ALPHA, COLOR, PACKED, ST0, ST1, Q0, Q1, PARTS };
    int32_t at[PARTS];
    uint32_t used; // A bit for each part
    bool has(int part) const { return used>>part&1; }
    static int part(uint32_t name) {
        switch (name) {
            case P_XY: return XY;
            case P_Z: return Z;
            case P_W: return W;
            case P_Q: return Q;
            case P_ALPHA: return ALPHA;
            case P_COLOR: return COLOR;
            case P_PACKED: return PACKED;
            case P_ST0: return ST0;
            case P_ST1: return ST1;
            case P_Q0: return Q0;
            case P_Q1: return Q1;
        }
        return -1;
    }
};
struct Space {
    bool clip=false; // Positions before the division by w, instead of places on the screen
    float left=0, top=0, width=0, height=0, from=0, to=1;
};
Layout layout{};
Space space;

GrVertex vertex(const void *given) {
    const auto read=[&](int part,int n=0) {
        float v;
        memcpy(&v,static_cast<const char *>(given)+layout.at[part]+n*4,4);
        return v;
    };
    GrVertex v{};
    v.r=v.g=v.b=v.a=255;
    v.oow=1;
    if (layout.has(Layout::XY)) { v.x=read(Layout::XY); v.y=read(Layout::XY,1); }
    if (layout.has(Layout::Z)) v.ooz=read(Layout::Z);
    if (layout.has(Layout::PACKED)) {
        uint32_t c;
        memcpy(&c,static_cast<const char *>(given)+layout.at[Layout::PACKED],4);
        v.a=float(c>>24); v.r=float(c>>16&255); v.g=float(c>>8&255); v.b=float(c&255);
    }
    const float bright=space.clip ? 255 : 1; // Colors end at 1 there
    if (layout.has(Layout::COLOR)) { v.r=read(Layout::COLOR)*bright; v.g=read(Layout::COLOR,1)*bright; v.b=read(Layout::COLOR,2)*bright; }
    if (layout.has(Layout::ALPHA)) v.a=read(Layout::ALPHA)*bright;
    if (space.clip) {
        const float q=layout.has(Layout::W) ? 1/read(Layout::W) : 1;
        v.x=v.x*q*space.width/2+space.left+space.width/2;
        v.y=v.y*q*space.height/2+space.top+space.height/2;
        v.ooz=(v.ooz*q*(space.to-space.from)/2+(space.from+space.to)/2)*65535;
        v.oow=q;
    }
    if (layout.has(Layout::Q)) v.oow=space.clip ? read(Layout::Q)*v.oow : read(Layout::Q);
    // What a unit does not get for itself comes from the one before it.
    float s=0, t=0, q=v.oow;
    for (int n=0;n<TMUS;n++) {
        if (layout.has(Layout::ST0+n)) {
            s=read(Layout::ST0+n);
            t=read(Layout::ST0+n,1);
            if (space.clip) { // From 0 to 1 over the texture, not yet divided
                const auto &u=glide.state.units[n];
                const float w=layout.has(Layout::W) ? 1/read(Layout::W) : 1;
                s*=w*levelWidth(0,u.shape);
                t*=w*levelHeight(0,u.shape);
            }
        }
        if (layout.has(Layout::Q0+n)) q=space.clip ? read(Layout::Q0+n)*(layout.has(Layout::W) ? 1/read(Layout::W) : 1) : read(Layout::Q0+n);
        v.tmu[n]={s,t,q};
    }
    return v;
}

// The end of the last strip or fan, which the next call can go on with
struct { GrVertex a, b; bool odd, any; } last{};
bool smoothed=false; // grEnable
// The bits name the edges on the outside: a to b, b to c and c to a.
void corners(const GrVertex &a,const GrVertex &b,const GrVertex &c,uint32_t edges=7) {
    if (smoothed) glide.smoothTriangle(a,b,c,edges);
    else glide.triangle(a,b,c,a);
}
void line(const GrVertex &a,const GrVertex &b) { if (smoothed) glide.smoothLine(a,b); else glide.line(a,b); }
void point(const GrVertex &p) { if (smoothed) glide.smoothPoint(p); else glide.point(p); }
template<class F> void primitives(uint32_t mode,int count,F at) {
    if (!glide.device || count<=0) return;
    switch (mode) {
        case DRAW_POINTS: for (int i=0;i<count;i++) point(at(i)); break;
        case DRAW_LINE_STRIP: for (int i=1;i<count;i++) line(at(i-1),at(i)); break;
        case DRAW_LINES: for (int i=1;i<count;i+=2) line(at(i-1),at(i)); break;
        case DRAW_TRIANGLES: for (int i=2;i<count;i+=3) corners(at(i-2),at(i-1),at(i)); break;
        case DRAW_STRIP: case DRAW_STRIP_ON: {
            int i=0;
            if (mode==DRAW_STRIP) {
                last.any=count>=2;
                if (!last.any) break;
                last.a=at(0); last.b=at(1); last.odd=false;
                i=2;
            }
            // Every other triangle runs the other way around, which culling has to know.
            for (;last.any && i<count;i++) {
                const GrVertex c=at(i);
                const uint32_t ends=(mode==DRAW_STRIP && i==2 ? 1 : 0)|(i==count-1 ? (last.odd ? 4 : 2) : 0);
                if (last.odd) corners(last.b,last.a,c,ends|2);
                else corners(last.a,last.b,c,ends|4);
                last.a=last.b; last.b=c; last.odd=!last.odd;
            }
            break;
        }
        case DRAW_POLYGON: case DRAW_FAN: case DRAW_FAN_ON: {
            int i=0;
            if (mode!=DRAW_FAN_ON) {
                last.any=count>=2;
                if (!last.any) break;
                last.a=at(0); last.b=at(1); last.odd=false;
                i=2;
            }
            for (;last.any && i<count;i++) {
                const GrVertex c=at(i);
                corners(last.a,last.b,c,(mode!=DRAW_FAN_ON && i==2 ? 1 : 0)|2|(i==count-1 ? 4 : 0));
                last.b=c;
            }
            break;
        }
        default: missing("a kind of vertex array");
    }
}
}
