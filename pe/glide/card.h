#pragma once
// What Glide 2 and 3 have in common: a card with its states, texture memory and pictures, on the project's own
// Direct3D core, which is linked into the DLL. See docs/glide.md.
#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <vector>
#include "values.h"
#include "textures.h"
#include "shader.h"
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {
void missing(const char *name) {
    static std::vector<const char *> seen;
    if (std::find(seen.begin(),seen.end(),name)!=seen.end()) return;
    seen.push_back(name);
    std::fprintf(stderr,"LegacyMetal unsupported %s\n",name);
}
template<class T> void drop(T *&p) { if (p) p->Release(); p=nullptr; }

// Everything that grGlideGetState hands out. It has to fit into the record of the program.
struct Unit {
    uint8_t function=FN_LOCAL, factor=0, alphaFunction=FN_LOCAL, alphaFactor=0, invert=0, alphaInvert=0;
    uint8_t clampS=0, clampT=0, minify=0, magnify=0, mipmap=0, trilinear=0, ncc=0, sourced=0, multibase=0;
    uint8_t small=0, large=0, shape=3, format=0, evenOdd=3, detailScale=0;
    int8_t detailBias=0;
    float lodBias=0, detailMost=0;
    uint32_t address=0, bases[4]={};
};
struct State {
    Unit units[TMUS];
    uint8_t function=FN_OTHER, factor=BY_ONE, local=0, other=0, invert=0;
    uint8_t alphaFunction=FN_OTHER, alphaFactor=BY_ONE, alphaLocal=LOCAL_CONSTANT, alphaOther=OTHER_CONSTANT, alphaInvert=0;
    uint8_t blend[4]={BLEND_ONE,BLEND_ZERO,BLEND_ONE,BLEND_ZERO};
    uint8_t alphaTest=7, reference=0, chroma=0, lit=0, flat=0, cull=0, depthMode=DEPTH_OFF, depthTest=1, depthMask=0, colorMask=1, alphaMask=1;
    uint8_t buffer=BUFFER_BACK, lowerLeft=0, lfbAlpha=255, lfbFormat=0, lfbOrder=0; // The last one: 1 turns the bytes of a word around, 2 changes its halves
    int16_t bias=0;
    uint16_t lfbDepth=0;
    uint32_t fogMode=0, color=0xffffffff, chromaColor=0, fogColor=0, hints=0;
    uint32_t clip[4]={0,0,0,0};
    uint8_t fog[FOG_STEPS]={};
};
static_assert(sizeof(State)<=sizeof(GrState));

struct Vertex { float x, y, z, rhw, color[4], oow, depth, first[3], second[3], at[2]; };
static_assert(sizeof(Vertex)==72);
constexpr DWORD AT_ONCE=0x100; // D3DPRESENT_FORCEIMMEDIATE, which the headers here lack
constexpr DWORD LAYOUT=D3DFVF_XYZRHW|D3DFVF_TEX5|D3DFVF_TEXCOORDSIZE4(0)|D3DFVF_TEXCOORDSIZE2(1)|D3DFVF_TEXCOORDSIZE3(2)|D3DFVF_TEXCOORDSIZE3(3)|D3DFVF_TEXCOORDSIZE2(4);

struct TextureKey {
    uint32_t unit, address, shape, tables; // The last one is a sum over the palette or the NCC table
    bool operator<(const TextureKey &o) const { return memcmp(this,&o,sizeof o)<0; }
};
struct Made { IDirect3DTexture9 *texture; uint32_t from, to; uint32_t bytes; uint64_t used; };

struct Lock {
    bool on=false, pipeline=false, alpha=false;
    int buffer=0, mode=0, origin=0;
    uint32_t stride=0;
    std::vector<uint32_t> bits, before; // Rows of the program
    std::vector<uint32_t> picture;
    std::vector<float> depth;
};

struct Glide {
    State state, sent;
    bool dirty=true;
    // The card
    IDirect3D9Ex *parent=nullptr;
    IDirect3DDevice9Ex *device=nullptr;
    IDirect3DSurface9 *output=nullptr, *deep=nullptr, *memory=nullptr;
    std::vector<IDirect3DSurface9 *> pictures; // The visible one first, then the ones to draw into
    IDirect3DTexture9 *fogTable=nullptr, *deepCopy=nullptr;
    HWND window=nullptr;
    bool frontDrawn=false;
    int width=0, height=0, colors=0;
    std::map<std::vector<uint8_t>,IDirect3DPixelShader9 *> shaders;
    std::vector<uint8_t> units[TMUS]={std::vector<uint8_t>(TEXTURE_MEMORY),std::vector<uint8_t>(TEXTURE_MEMORY)};
    Tables tables[TMUS];
    uint32_t sums[TMUS][3]={}; // Of the tables, which tell textures with other colors apart
    std::map<TextureKey,Made> made;
    uint64_t clock=0, madeBytes=0;
    std::vector<Vertex> waiting;
    D3DPRIMITIVETYPE waitingType=D3DPT_TRIANGLELIST;
    uint32_t trianglesIn=0, trianglesOut=0;
    Lock locks[2]; // For reading and for writing

    // Changes a state. Whatever waits is drawn with the old one first.
    template<class F> void change(F f) {
        State next=state;
        f(next);
        if (!memcmp(&next,&state,sizeof next)) return;
        flush();
        memcpy(&state,&next,sizeof next);
        dirty=true;
    }
    static bool unitOk(int n) { return n==TMU0 || n==TMU1; }

    // Colors arrive in the order that grSstWinOpen was given.
    static uint32_t ordered(uint32_t c,int order) {
        switch (order) {
            case 1: return (c&0xff00ff00)|(c>>16&255)|(c&255)<<16;
            case 2: return c>>8|c<<24;
            case 3: return c>>24|(c>>8&0xff00)|(c<<8&0xff0000)|c<<24;
        }
        return c;
    }
    uint32_t color(uint32_t c) const { return ordered(c,colors); }

    bool waved() const { return state.depthMode==DEPTH_W || state.depthMode==DEPTH_W_BIAS; } // With a W-buffer
    // The bias stands in for the depth of a pixel when it is compared, and the pixel's own depth is written.
    bool stands() const { return state.depthMode>=DEPTH_Z_BIAS; }
    // Only then both are needed at once. A test that always or never passes does not need the bias.
    bool held() const { return stands() && state.depthMask && state.depthTest!=0 && state.depthTest!=7; }
    // Blending with the color before fog takes two steps for each triangle.
    bool unfogged() const { return state.blend[1]==BLEND_SATURATE && (state.fogMode&3); }
    // Depth numbers of the program against ours. A W-buffer has floats with 4 bits of exponent and 12 of mantissa.
    // Ours holds 1/w, which stays precise far away.
    float depthOf(uint16_t v) const { return waved() ? 1/std::ldexp(1+(v&4095)/4096.f,v>>12) : v/65535.f; }
    uint16_t depthNumber(float z) const {
        if (!waved()) return uint16_t(std::clamp(z,0.f,1.f)*65535+0.5f);
        if (!(z>1/65536.f)) return 0xffff;
        int e;
        const float m=std::frexp(1/std::min(z,1.f),&e); // From a half up to 1
        return uint16_t(std::min((e-1)*4096+int((m*2-1)*4096+0.5f),65535));
    }

    // The window of the picture. It lies over that of the program, never has the focus and lets the pointer through.
    static LRESULT CALLBACK answer(HWND w,UINT message,WPARAM a,LPARAM b) {
        switch (message) {
            case WM_NCHITTEST: return HTTRANSPARENT;
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_ERASEBKGND: return 1;
        }
        return DefWindowProcW(w,message,a,b);
    }
    static HWND cover(HWND owner) {
        WNDCLASSW c{};
        c.lpfnWndProc=answer;
        c.hInstance=reinterpret_cast<HINSTANCE>(&__ImageBase);
        c.lpszClassName=L"LegacyMetal Glide";
        RegisterClassW(&c); // Fails harmlessly the second time
        MONITORINFO m{};
        m.cbSize=sizeof m;
        GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTOPRIMARY),&m);
        const RECT &r=m.rcMonitor;
        const HWND made=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TRANSPARENT,c.lpszClassName,L"Glide",WS_POPUP,r.left,r.top,r.right-r.left,r.bottom-r.top,
                                        owner,nullptr,c.hInstance,nullptr);
        if (made) SetLayeredWindowAttributes(made,0,255,LWA_ALPHA);
        if (made) visible(made,true);
        return made;
    }
    // Hands the display to the desktop and back
    static void visible(HWND w,bool on) {
        char hidden[2]; // For tests that show nothing
        if (w && !GetEnvironmentVariableA("LEGACYMETAL_HIDDEN",hidden,2)) ShowWindow(w,on ? SW_SHOWNOACTIVATE : SW_HIDE);
    }

    // Opening and closing
    bool open(HWND given,int w,int h,int order,int origin,int count) {
        close();
        // The cards took over the monitor and left the program's window alone. Programs that see their window change
        // can stop drawing, so the picture gets a window of its own.
        if (given) given=GetAncestor(given,GA_ROOT);
        else given=GetActiveWindow();
        window=cover(given);
        if (!window || w<=0 || h<=0 || FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION,&parent))) return fail("a window");
        D3DPRESENT_PARAMETERS p{};
        p.BackBufferWidth=w;
        p.BackBufferHeight=h;
        p.BackBufferFormat=D3DFMT_X8R8G8B8;
        p.SwapEffect=D3DSWAPEFFECT_DISCARD;
        p.hDeviceWindow=window;
        D3DDISPLAYMODEEX mode{sizeof mode,UINT(w),UINT(h),0,D3DFMT_X8R8G8B8,D3DSCANLINEORDERING_PROGRESSIVE};
        if (FAILED(parent->CreateDeviceEx(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_FPU_PRESERVE,&p,&mode,&device))) return fail("the device");
        width=w;
        height=h;
        colors=order;
        for (int i=0;i<std::clamp(count,2,3);i++) {
            IDirect3DSurface9 *s=nullptr;
            if (FAILED(device->CreateRenderTarget(w,h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&s,nullptr))) return fail("a picture");
            pictures.push_back(s);
            device->ColorFill(s,nullptr,0xff000000);
        }
        if (FAILED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&output)) ||
            FAILED(device->CreateDepthStencilSurface(w,h,D3DFMT_D32F_LOCKABLE,D3DMULTISAMPLE_NONE,0,FALSE,&deep,nullptr)) ||
            FAILED(device->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,nullptr)) ||
            FAILED(device->CreateTexture(FOG_STEPS,1,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&fogTable,nullptr))) return fail("its buffers");
        device->SetDepthStencilSurface(deep);
        device->SetFVF(LAYOUT);
        const State fresh;
        memcpy(&state,&fresh,sizeof state);
        state.lowerLeft=origin==ORIGIN_LOWER;
        state.clip[2]=w;
        state.clip[3]=h;
        dirty=true;
        target();
        device->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0);
        std::fprintf(stderr,"LegacyMetal Glide opened %dx%d colors=%d origin=%d buffers=%d\n",w,h,order,origin,count);
        return true;
    }
    bool fail(const char *what) {
        std::fprintf(stderr,"LegacyMetal Glide could not make %s\n",what);
        close();
        return false;
    }
    void close() {
        waiting.clear();
        for (auto &m : made) m.second.texture->Release();
        made.clear();
        madeBytes=0;
        for (auto &s : shaders) if (s.second) s.second->Release();
        shaders.clear();
        for (auto &p : pictures) drop(p);
        pictures.clear();
        for (auto &l : locks) l=Lock();
        drop(fogTable);
        drop(deepCopy);
        drop(memory);
        drop(deep);
        drop(output);
        drop(device);
        drop(parent);
        if (window && IsWindow(window)) DestroyWindow(window);
        window=nullptr;
        width=height=0;
        frontDrawn=false;
    }

    // Pictures
    IDirect3DSurface9 *picture(int buffer) { return pictures[buffer==BUFFER_FRONT ? 0 : buffer==BUFFER_TRIPLE ? pictures.size()-1 : 1]; }
    void target() { device->SetRenderTarget(0,picture(state.buffer)); }
    void show(int interval) {
        frontDrawn=false;
        device->StretchRect(pictures[0],nullptr,output,nullptr,D3DTEXF_NONE);
        for (int i=1;i<interval;i++) device->WaitForVBlank(0);
        device->PresentEx(nullptr,nullptr,nullptr,nullptr,interval ? 0 : AT_ONCE);
    }
    void showFront() { // After something was drawn on the visible picture
        flush();
        if (frontDrawn) show(0);
    }
    void swap(int interval) {
        if (!device) return;
        flush();
        std::rotate(pictures.begin(),pictures.begin()+1,pictures.end());
        show(interval);
        target();
        dirty=true;
    }
    RECT clip() const {
        RECT r={LONG(state.clip[0]),LONG(state.clip[1]),LONG(state.clip[2]),LONG(state.clip[3])};
        if (state.lowerLeft) { r.top=height-LONG(state.clip[3]); r.bottom=height-LONG(state.clip[1]); }
        const RECT all={0,0,width,height};
        if (!IntersectRect(&r,&r,&all)) r={};
        return r;
    }
    // The depth buffer and the alpha plane share the same memory on the cards.
    bool alphaPlane() const { return state.alphaMask && state.depthMode==DEPTH_OFF; }
    void clear(uint32_t c,int alpha,uint16_t depth) {
        if (!device) return;
        flush();
        const RECT r=clip();
        if (IsRectEmpty(&r)) return;
        device->SetScissorRect(&r);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);
        const DWORD flags=(state.colorMask ? D3DCLEAR_TARGET : 0)|(state.depthMode!=DEPTH_OFF && state.depthMask ? D3DCLEAR_ZBUFFER : 0);
        if (!state.colorMask && alphaPlane()) clearAlpha(alpha);
        else if (flags) device->Clear(0,nullptr,flags,(color(c)&0xffffff)|(alphaPlane() ? uint32_t(alpha)<<24 : 0xff000000),depthOf(depth),0);
        frontDrawn |= state.buffer==BUFFER_FRONT && state.colorMask;
        dirty=true;
    }

    void clearAlpha(int alpha) {
        const State keep=state;
        const uint32_t in=trianglesIn, out=trianglesOut;
        state.alphaFunction=FN_LOCAL; state.alphaLocal=LOCAL_CONSTANT; state.alphaInvert=0;
        state.color=uint32_t(alpha)<<24;
        state.blend[0]=state.blend[2]=BLEND_ONE; state.blend[1]=state.blend[3]=BLEND_ZERO;
        state.alphaTest=7; state.chroma=state.cull=state.lit=0; state.fogMode=0;
        dirty=true;
        const float w=float(width), h=float(height);
        const GrVertex a{0,0,0,0,0,0,0,0,1,{}}, b{w,0,0,0,0,0,0,0,1,{}}, c{w,h,0,0,0,0,0,0,1,{}}, d{0,h,0,0,0,0,0,0,1,{}};
        triangle(a,b,c,a);
        triangle(a,c,d,a);
        flush();
        state=keep;
        trianglesIn=in; trianglesOut=out;
        dirty=true;
    }

    // Texture memory
    void changed(int n,uint32_t from,uint32_t to) {
        dirty=true;
        for (auto i=made.begin();i!=made.end();) {
            if (int(i->first.unit)==n && i->second.from<to && i->second.to>from) {
                madeBytes-=i->second.bytes;
                i->second.texture->Release();
                i=made.erase(i);
            } else ++i;
        }
    }
    void write(int n,uint32_t at,const void *data,uint32_t size) {
        if (at>=TEXTURE_MEMORY) return;
        size=std::min(size,TEXTURE_MEMORY-at);
        uint8_t *to=units[n].data()+at;
        if (!memcmp(to,data,size)) return;
        flush(); // What waits still wants the old one
        memcpy(to,data,size);
        changed(n,at,at+size);
    }
    void download(int n,uint32_t start,int level,int large,int shape,int format,uint32_t evenOdd,const void *data,int first,int last) {
        if (!unitOk(n) || !data || !sound(level,large,shape,format)) { missing("a texture of this kind"); return; }
        if (!holds(evenOdd,level)) return;
        const int rows=levelHeight(level,shape), row=levelWidth(level,shape)*texelBytes(format);
        first=std::max(first,0);
        last=std::min(last,rows-1);
        if (last>=first) write(n,start+levelOffset(large,level,shape,format,evenOdd)+first*row,data,(last-first+1)*row);
    }
    void downloadAll(int n,uint32_t start,uint32_t evenOdd,const GrTexInfo &t) {
        if (!t.data || !sound(t.small,t.large,t.aspect,t.format)) return;
        auto from=static_cast<const char *>(t.data);
        for (int i=t.large;i<=t.small;i++) {
            download(n,start,i,t.large,t.aspect,t.format,evenOdd,from,0,255);
            from+=levelBytes(i,t.aspect,t.format);
        }
    }
    static uint32_t sum(const void *data,size_t size) {
        uint32_t s=2166136261u, v;
        for (size_t i=0;i<size;i+=4) { memcpy(&v,static_cast<const char *>(data)+i,4); s=(s^v)*16777619u; s^=s>>15; }
        return s;
    }
    void table(int n,uint32_t type,const void *data,int first,int last) {
        if (!unitOk(n) || !data || type>TABLE_PALETTE) return;
        auto &t=tables[n];
        Tables next=t;
        if (type==TABLE_PALETTE) {
            for (int i=std::max(first,0);i<=std::min(last,255);i++) next.palette[i]=static_cast<const uint32_t *>(data)[i]&0xffffff;
        } else memcpy(next.ncc[type],static_cast<const GuNccTable *>(data)->packed,sizeof next.ncc[0]);
        if (!memcmp(&next,&t,sizeof t)) return;
        flush();
        t=next;
        sums[n][type]=type==TABLE_PALETTE ? sum(t.palette,sizeof t.palette) : sum(t.ncc[type],sizeof t.ncc[type]);
        dirty=true;
    }
    uint32_t levelAddress(const Unit &u,int level) const {
        if (!u.multibase) return u.address+levelOffset(u.large,level,u.shape,u.format,u.evenOdd);
        return level<3 ? u.bases[level] : u.bases[3]+levelOffset(3,level,u.shape,u.format,u.evenOdd);
    }
    IDirect3DTexture9 *texture(int n) {
        const Unit &u=state.units[n];
        if (!u.sourced) return nullptr;
        const bool palette=u.format==TEX_P8 || u.format==TEX_AP88, ncc=u.format==TEX_YIQ || u.format==TEX_AYIQ;
        TextureKey key{uint32_t(n),u.address,uint32_t(u.small|u.large<<4|u.shape<<8|u.format<<12|u.evenOdd<<16|u.multibase<<20|u.ncc<<21),
                       palette ? sums[n][TABLE_PALETTE] : ncc ? sums[n][u.ncc] : 0};
        if (!ncc) key.shape&=~(1u<<21);
        if (u.multibase) key.address=sum(u.bases,sizeof u.bases);
        auto found=made.find(key);
        if (found!=made.end()) {
            found->second.used=++clock;
            return found->second.texture;
        }
        Made m{nullptr,~0u,0,0,++clock};
        const int w=levelWidth(u.large,u.shape), h=levelHeight(u.large,u.shape);
        if (FAILED(device->CreateTexture(w,h,u.small-u.large+1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&m.texture,nullptr))) return nullptr;
        for (int level=u.large;level<=u.small;level++) {
            // A unit that holds every other level shows the next smaller one in place of a missing one.
            int from=level;
            if (!holds(u.evenOdd,from)) from=from<u.small ? from+1 : from-1;
            if (from<u.large) from=level;
            const uint32_t at=levelAddress(u,from), size=levelBytes(from,u.shape,u.format);
            const int fw=levelWidth(from,u.shape), fh=levelHeight(from,u.shape), lw=levelWidth(level,u.shape), lh=levelHeight(level,u.shape), bytes=texelBytes(u.format);
            m.from=std::min(m.from,at);
            m.to=std::max(m.to,at+size);
            m.bytes+=lw*lh*4;
            D3DLOCKED_RECT l;
            if (FAILED(m.texture->LockRect(level-u.large,&l,nullptr,0))) continue;
            for (int y=0;y<lh;y++) {
                auto to=reinterpret_cast<uint32_t *>(static_cast<char *>(l.pBits)+y*l.Pitch);
                for (int x=0;x<lw;x++) {
                    const uint32_t place=at+(y*fh/lh*fw+x*fw/lw)*bytes;
                    to[x]=place+bytes<=TEXTURE_MEMORY ? texel(&units[n][place],u.format,tables[n],tables[n].ncc[u.ncc]) : 0;
                }
            }
            m.texture->UnlockRect(level-u.large);
        }
        madeBytes+=m.bytes;
        made[key]=m;
        // Moving palettes make many versions of a texture. The ones that were not used for the longest time go.
        while (madeBytes>96u<<20 && made.size()>2) {
            auto old=made.begin();
            for (auto i=made.begin();i!=made.end();++i) if (i->second.used<old->second.used) old=i;
            if (old->second.used+1>=clock) break;
            madeBytes-=old->second.bytes;
            old->second.texture->Release();
            made.erase(old);
        }
        return m.texture;
    }

    // Drawing
    ShaderKey shaderKey() const {
        ShaderKey k{};
        const auto &s=state;
        k.function=s.function; k.factor=s.factor; k.local=s.local; k.other=s.other; k.invert=s.invert;
        k.alphaFunction=s.alphaFunction; k.alphaFactor=s.alphaFactor; k.alphaLocal=s.alphaLocal; k.alphaOther=s.alphaOther; k.alphaInvert=s.alphaInvert;
        k.chroma=s.chroma;
        k.lit=s.lit;
        k.fog=s.fogMode&3;
        k.multiply=k.fog && (s.fogMode&FOG_MULT2);
        k.add=k.fog && (s.fogMode&FOG_ADD2);
        if (held()) {
            k.held=s.depthTest&7;
            if (waved()) k.held=(k.held&2)|(k.held&1)<<2|(k.held&4)>>2; // 1/w turns the order around
        }
        // A unit that nobody asks counts as empty, so that its states make no new shaders.
        for (int n=0;n<TMUS && (n ? usesSecond(k) : usesTexture(k));n++) {
            auto &u=s.units[n];
            k.units[n]={u.function,u.factor,u.alphaFunction,u.alphaFactor,u.invert,u.alphaInvert,u.trilinear,0};
        }
        return k;
    }
    IDirect3DPixelShader9 *shader(const ShaderKey &k) {
        const auto raw=reinterpret_cast<const uint8_t *>(&k);
        auto &s=shaders[std::vector<uint8_t>(raw,raw+sizeof k)];
        if (!s) {
            // With LEGACYMETAL_TRACE=1 every new way to color pixels is written to the log once.
            char traced[2];
            if (GetEnvironmentVariableA("LEGACYMETAL_TRACE",traced,2)==1 && traced[0]=='1') {
                std::fprintf(stderr,"trace units color=%d,%d,%d,%d,%d alpha=%d,%d,%d,%d,%d",k.function,k.factor,k.local,k.other,k.invert,k.alphaFunction,k.alphaFactor,k.alphaLocal,k.alphaOther,k.alphaInvert);
                for (int n=0;n<TMUS;n++) { auto &u=k.units[n]; std::fprintf(stderr," chip%d=%d,%d,%d,%d,%d%d%d format=%d size=%d-%d/%d",n,u.function,u.factor,u.alphaFunction,u.alphaFactor,u.invert,u.alphaInvert,u.trilinear,state.units[n].format,state.units[n].large,state.units[n].small,state.units[n].shape); }
                std::fprintf(stderr," chroma=%d lit=%d fog=%d%d%d blend=%d,%d,%d,%d test=%d/%d depth=%d,%d,%d constant=%08x vertex=%.0f,%.0f,%.0f,%.0f\n",k.chroma,k.lit,k.fog,k.multiply,k.add,state.blend[0],state.blend[1],state.blend[2],state.blend[3],state.alphaTest,state.reference,
                             state.depthMode,state.depthTest,state.depthMask,unsigned(state.color),waiting[0].color[0]*255,waiting[0].color[1]*255,waiting[0].color[2]*255,waiting[0].color[3]*255);
            }
            const auto code=ShaderWriter().write(k);
            if (FAILED(device->CreatePixelShader(reinterpret_cast<const DWORD *>(code.data()),&s))) std::fprintf(stderr,"LegacyMetal Glide shader refused\n");
        }
        return s;
    }
    static DWORD blend(int f,bool source,bool alphaPlane) {
        switch (f) {
            case BLEND_SRC_ALPHA: return D3DBLEND_SRCALPHA;
            case BLEND_COLOR: return source ? D3DBLEND_DESTCOLOR : D3DBLEND_SRCCOLOR;
            case BLEND_DST_ALPHA: return alphaPlane ? D3DBLEND_DESTALPHA : D3DBLEND_ONE;
            case BLEND_ONE: return D3DBLEND_ONE;
            case BLEND_INV_SRC_ALPHA: return D3DBLEND_INVSRCALPHA;
            case BLEND_INV_COLOR: return source ? D3DBLEND_INVDESTCOLOR : D3DBLEND_INVSRCCOLOR;
            case BLEND_INV_DST_ALPHA: return alphaPlane ? D3DBLEND_INVDESTALPHA : D3DBLEND_ZERO;
            case BLEND_SATURATE:
                if (source) return alphaPlane ? D3DBLEND_SRCALPHASAT : D3DBLEND_ZERO;
                return D3DBLEND_SRCCOLOR; // The color before fog
        }
        return D3DBLEND_ZERO;
    }
    static DWORD addressing(int clamp) { return clamp==2 ? D3DTADDRESS_MIRROR : clamp ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP; }
    static void floats(uint32_t c,float *to) {
        for (int i=0;i<4;i++) to[i]=(c>>(i==3 ? 24 : 16-i*8)&255)/255.f;
    }
    void prepare() {
        if (!dirty) return;
        dirty=false;
        const auto &s=state;
        const auto set=[&](D3DRENDERSTATETYPE t,DWORD v) { device->SetRenderState(t,v); };
        const RECT r=clip();
        device->SetScissorRect(&r);
        set(D3DRS_SCISSORTESTENABLE,TRUE);
        set(D3DRS_CULLMODE,D3DCULL_NONE);
        set(D3DRS_LIGHTING,FALSE);
        set(D3DRS_CLIPPING,FALSE);
        set(D3DRS_ZENABLE,s.depthMode!=DEPTH_OFF);
        set(D3DRS_ZWRITEENABLE,s.depthMask!=0);
        // 1/w falls with the distance, so the order turns around.
        int test=s.depthTest&7;
        if (waved()) test=(test&2)|(test&1)<<2|(test&4)>>2;
        set(D3DRS_ZFUNC,held() ? D3DCMP_ALWAYS : test+D3DCMP_NEVER); // The shader compares then
        set(D3DRS_ALPHATESTENABLE,s.alphaTest!=7);
        set(D3DRS_ALPHAFUNC,(s.alphaTest&7)+D3DCMP_NEVER);
        set(D3DRS_ALPHAREF,s.reference);
        const bool plane=alphaPlane();
        const DWORD from=blend(s.blend[0],true,plane), to=blend(s.blend[1],false,plane);
        const DWORD alphaFrom=s.blend[2]==BLEND_ONE ? D3DBLEND_ONE : D3DBLEND_ZERO, alphaTo=s.blend[3]==BLEND_ONE ? D3DBLEND_ONE : D3DBLEND_ZERO;
        set(D3DRS_ALPHABLENDENABLE,from!=D3DBLEND_ONE || to!=D3DBLEND_ZERO || alphaFrom!=D3DBLEND_ONE || alphaTo!=D3DBLEND_ZERO);
        set(D3DRS_SRCBLEND,from);
        set(D3DRS_DESTBLEND,to);
        set(D3DRS_SEPARATEALPHABLENDENABLE,TRUE);
        set(D3DRS_SRCBLENDALPHA,alphaFrom);
        set(D3DRS_DESTBLENDALPHA,alphaTo);
        set(D3DRS_COLORWRITEENABLE,(s.colorMask ? 7 : 0)|(plane ? 8 : 0));

        const ShaderKey k=shaderKey();
        device->SetPixelShader(shader(k));
        float c[C_COUNT][4]={};
        floats(s.color,c[C_COLOR]);
        floats(s.fogColor,c[C_FOG]);
        floats(s.chromaColor,c[C_CHROMA]);
        c[C_CHROMA][3]=3.8e-6f; // Half a step of 8 bits, squared
        c[C_DEPTH][0]=depthOf(uint16_t(s.bias));
        c[C_DEPTH][waved() ? 2 : 1]=waved() ? 1/8192.f : 0.5f/65535; // Half a step of the buffer
        for (int n=0;n<TMUS;n++) {
            auto &u=s.units[n];
            // 256 steps along the longer side, whatever the size
            c[C_SCALE][n*2]=1.f/levelWidth(0,u.shape);
            c[C_SCALE][n*2+1]=1.f/levelHeight(0,u.shape);
            float *detail=c[C_DETAIL0+n], *lod=c[C_LOD0+n];
            detail[0]=u.detailBias;
            detail[1]=float(1<<(u.detailScale&7))/255;
            detail[2]=u.detailMost;
            lod[0]=u.lodBias;
            lod[1]=u.large;
            lod[2]=u.mipmap ? u.small : u.large;
            const bool used=n ? usesSecond(k) : usesTexture(k);
            device->SetTexture(n,used ? texture(n) : nullptr);
            if (!used) continue;
            const auto sampler=[&](D3DSAMPLERSTATETYPE t,DWORD v) { device->SetSamplerState(n,t,v); };
            sampler(D3DSAMP_ADDRESSU,addressing(u.clampS));
            sampler(D3DSAMP_ADDRESSV,addressing(u.clampT));
            sampler(D3DSAMP_MINFILTER,u.minify ? D3DTEXF_LINEAR : D3DTEXF_POINT);
            sampler(D3DSAMP_MAGFILTER,u.magnify ? D3DTEXF_LINEAR : D3DTEXF_POINT);
            sampler(D3DSAMP_MIPFILTER,u.mipmap ? D3DTEXF_POINT : D3DTEXF_NONE);
            // The cards cut the level off and Metal rounds it.
            const float bias=u.lodBias-0.5f;
            DWORD bits;
            memcpy(&bits,&bias,4);
            sampler(D3DSAMP_MIPMAPLODBIAS,bits);
        }
        if (k.fog==FOG_TABLE) {
            if (memcmp(sent.fog,s.fog,sizeof s.fog) || !sent.fogMode) {
                D3DLOCKED_RECT l;
                if (SUCCEEDED(fogTable->LockRect(0,&l,nullptr,0))) {
                    for (int i=0;i<FOG_STEPS;i++) static_cast<uint32_t *>(l.pBits)[i]=s.fog[i]*0x01010101u;
                    fogTable->UnlockRect(0);
                }
                memcpy(sent.fog,s.fog,sizeof s.fog);
                sent.fogMode=1;
            }
            device->SetTexture(2,fogTable);
            device->SetSamplerState(2,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
            device->SetSamplerState(2,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
            device->SetSamplerState(2,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
            device->SetSamplerState(2,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
        }
        device->SetPixelShaderConstantF(0,c[0],C_COUNT);
    }
    // A copy of the depth buffer that shaders can read
    void copyDepth() {
        std::vector<float> all;
        D3DLOCKED_RECT l;
        if (!deepCopy && FAILED(device->CreateTexture(width,height,1,D3DUSAGE_DYNAMIC,D3DFMT_R32F,D3DPOOL_DEFAULT,&deepCopy,nullptr))) return;
        if (!readDepth(all) || FAILED(deepCopy->LockRect(0,&l,nullptr,0))) return;
        for (int y=0;y<height;y++) memcpy(static_cast<char *>(l.pBits)+y*l.Pitch,&all[size_t(y)*width],width*4);
        deepCopy->UnlockRect(0);
        device->SetTexture(3,deepCopy);
        for (auto t : {D3DSAMP_ADDRESSU,D3DSAMP_ADDRESSV}) device->SetSamplerState(3,t,D3DTADDRESS_CLAMP);
        for (auto t : {D3DSAMP_MINFILTER,D3DSAMP_MAGFILTER}) device->SetSamplerState(3,t,D3DTEXF_POINT);
    }
    void flush() {
        if (waiting.empty() || !device) return;
        prepare();
        if (held()) copyDepth();
        const UINT corners=waitingType==D3DPT_TRIANGLELIST ? 3 : waitingType==D3DPT_LINELIST ? 2 : 1;
        const auto draw=[&] { device->DrawPrimitiveUP(waitingType,UINT(waiting.size())/corners,waiting.data(),sizeof(Vertex)); };
        if (unfogged()) {
            // First the picture times the color before fog, then the fogged color on top
            const auto &s=state;
            if (s.blend[0]==BLEND_COLOR || s.blend[0]==BLEND_INV_COLOR || s.blend[0]==BLEND_SATURATE) missing("this blending with the color before fog");
            ShaderKey k=shaderKey();
            k.fog=k.multiply=k.add=0;
            device->SetPixelShader(shader(k));
            device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
            device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ZERO);
            device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
            device->SetRenderState(D3DRS_COLORWRITEENABLE,s.colorMask ? 7 : 0);
            draw();
            dirty=true;
            prepare();
            device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
            device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);
            dirty=true;
        }
        draw();
        frontDrawn |= state.buffer==BUFFER_FRONT;
        waiting.clear();
    }
    // Many programs add a large number to round positions to a sixteenth. The cards do not see it.
    static float place(float v) {
        constexpr float round=786432; // 3 times 2 to the 18th
        return v>round/2 ? v-round : v<-round/2 ? v+round : v;
    }
    void add(const GrVertex &v,const GrVertex &first) {
        const auto &s=state;
        const GrVertex &c=s.flat ? first : v;
        Vertex o;
        // Pixels have their centers half a pixel further than in Direct3D 9.
        o.x=place(v.x)-0.5f;
        o.y=(s.lowerLeft ? height-place(v.y) : place(v.y))-0.5f;
        o.rhw=1;
        o.color[0]=c.r/255; o.color[1]=c.g/255; o.color[2]=c.b/255; o.color[3]=c.a/255;
        o.oow=v.oow;
        o.depth=v.ooz/65535;
        o.at[0]=(o.x+0.5f)/width;
        o.at[1]=(o.y+0.5f)/height;
        if (stands()) o.z=s.depthMask ? (waved() ? v.oow : o.depth) : depthOf(uint16_t(s.bias));
        else o.z=s.depthMode==DEPTH_OFF ? 0 : waved() ? v.oow*std::exp2(-s.bias/4096.f) : o.depth+s.bias/65535.f;
        // The second unit uses the numbers of the first, unless a hint says that they differ.
        const float q=s.hints&W_DIFF_TMU0 ? v.tmu[0].oow : v.oow;
        o.first[0]=v.tmu[0].sow; o.first[1]=v.tmu[0].tow; o.first[2]=q;
        const auto &t=v.tmu[s.hints&ST_DIFF_TMU1 ? 1 : 0];
        o.second[0]=t.sow; o.second[1]=t.tow; o.second[2]=s.hints&W_DIFF_TMU1 ? v.tmu[1].oow : q;
        waiting.push_back(o);
    }
    void begin(D3DPRIMITIVETYPE type) {
        if (type!=waitingType || waiting.size()>=30000 || held() || unfogged()) flush();
        waitingType=type;
    }
    void triangle(const GrVertex &a,const GrVertex &b,const GrVertex &c,const GrVertex &first) {
        if (!device) return;
        trianglesIn++;
        if (state.cull) {
            const float area=(a.x-b.x)*(b.y-c.y)-(b.x-c.x)*(a.y-b.y);
            if (area==0 || (area<0)==(state.cull==1)) return;
        }
        trianglesOut++;
        begin(D3DPT_TRIANGLELIST);
        add(a,first);
        add(b,first);
        add(c,first);
    }
    void polygon(int count,const int *list,const GrVertex *v) {
        if (!v) return;
        const auto at=[&](int i) -> const GrVertex & { return v[list ? list[i] : i]; };
        for (int i=2;i<count;i++) triangle(at(0),at(i-1),at(i),at(0));
    }
    void line(const GrVertex &a,const GrVertex &b) {
        if (!device) return;
        begin(D3DPT_LINELIST);
        add(a,a);
        add(b,a);
    }
    void point(const GrVertex &p) {
        if (!device) return;
        begin(D3DPT_POINTLIST);
        add(p,p);
    }

    // Smoothed edges. The cards had the alpha of vertices run out to zero over a rim outside the shape, and
    // programs blend by it. The rim here is one pixel wide.
    void rim(const GrVertex &v,const GrVertex &first,float x,float y) {
        GrVertex o=v;
        o.x=place(v.x)+x;
        o.y=place(v.y)+y;
        add(o,first);
        if (x || y) waiting.back().color[3]=0;
    }
    // The edge after corner i gets a rim if its bit is set, and with all bits set the corners as well.
    void smooth(const GrVertex *const *p,int count,uint32_t edges,const GrVertex &first) {
        if (!device || count<3) return;
        float area=0;
        for (int i=0;i<count;i++) { const auto &a=*p[i], &b=*p[(i+1)%count]; area+=place(a.x)*place(b.y)-place(b.x)*place(a.y); }
        if (area==0 || (state.cull && (area<0)==(state.cull==1))) return;
        const auto out=[&](int i,float &x,float &y) {
            const auto &a=*p[i], &b=*p[(i+1)%count];
            x=place(b.y)-place(a.y);
            y=place(a.x)-place(b.x);
            const float l=std::sqrt(x*x+y*y)*(area<0 ? -1 : 1);
            if (l==0) return false;
            x/=l; y/=l;
            return true;
        };
        for (int i=0;i<count;i++) {
            float x, y, u, w;
            if (!(i>31 || edges>>i&1) || !out(i,x,y)) continue;
            const auto &a=*p[i], &b=*p[(i+1)%count];
            begin(D3DPT_TRIANGLELIST);
            rim(a,first,0,0); rim(b,first,0,0); rim(b,first,x,y);
            begin(D3DPT_TRIANGLELIST);
            rim(a,first,0,0); rim(b,first,x,y); rim(a,first,x,y);
            if (edges!=~0u || !out((i+1)%count,u,w)) continue;
            const float l=std::hypot(x+u,y+w), mx=l>0 ? (x+u)/l : x, my=l>0 ? (y+w)/l : y; // Halfway, for a round corner
            begin(D3DPT_TRIANGLELIST);
            rim(b,first,0,0); rim(b,first,x,y); rim(b,first,mx,my);
            begin(D3DPT_TRIANGLELIST);
            rim(b,first,0,0); rim(b,first,mx,my); rim(b,first,u,w);
        }
    }
    void smoothPolygon(int count,const int *list,const GrVertex *v) {
        if (!v || count<3) return;
        polygon(count,list,v);
        std::vector<const GrVertex *> p;
        for (int i=0;i<count;i++) p.push_back(&v[list ? list[i] : i]);
        smooth(p.data(),count,~0u,*p[0]);
    }
    void smoothTriangle(const GrVertex &a,const GrVertex &b,const GrVertex &c,uint32_t edges) {
        triangle(a,b,c,a);
        const GrVertex *const p[]={&a,&b,&c};
        if (edges) smooth(p,3,edges,a);
    }
    void smoothLine(const GrVertex &a,const GrVertex &b) {
        if (!device) return;
        const bool flat=std::fabs(place(b.x)-place(a.x))>=std::fabs(place(b.y)-place(a.y));
        for (float side : {-1.f,1.f}) {
            const float x=flat ? 0 : side, y=flat ? side : 0;
            begin(D3DPT_TRIANGLELIST);
            rim(a,a,0,0); rim(b,a,0,0); rim(b,a,x,y);
            begin(D3DPT_TRIANGLELIST);
            rim(a,a,0,0); rim(b,a,x,y); rim(a,a,x,y);
        }
    }
    void smoothPoint(const GrVertex &p) { // Reaches up to four pixels
        if (!device) return;
        static constexpr float at[][2]={{-1,-1},{1,-1},{1,1},{-1,1},{-1,-1}};
        for (int i=0;i<4;i++) {
            begin(D3DPT_TRIANGLELIST);
            rim(p,p,0,0); rim(p,p,at[i][0],at[i][1]); rim(p,p,at[i+1][0],at[i+1][1]);
        }
    }

    // The frame buffer
    static uint32_t pack(uint32_t c,int mode) {
        const uint32_t a=c>>24, r=c>>16&255, g=c>>8&255, b=c&255;
        switch (mode&3) {
            case LFB_555: return r>>3<<10|g>>3<<5|b>>3;
            case LFB_1555: return a>>7<<15|r>>3<<10|g>>3<<5|b>>3;
        }
        return r>>3<<11|g>>2<<5|b>>3;
    }
    // Keeps the alpha of the old pixel where the format has none.
    uint32_t unpack(uint32_t v,int mode,uint32_t old) const {
        uint32_t c;
        switch (mode) {
            case LFB_888: c=(v&0xffffff)|(old&0xff000000); return state.lfbFormat==2 || state.lfbFormat==3 ? (ordered(v,state.lfbFormat)&0xffffff)|(old&0xff000000) : ordered(c,state.lfbFormat);
            case LFB_8888: return ordered(v,state.lfbFormat);
            case LFB_555: case LFB_555_DEPTH: c=(old&0xff000000)|(texel16(v,TEX_1555)&0xffffff); break;
            case LFB_1555: case LFB_1555_DEPTH: c=texel16(v,TEX_1555); break;
            default: c=(old&0xff000000)|(texel16(v,TEX_565)&0xffffff);
        }
        return state.lfbFormat&1 ? ordered(c,1) : c; // Only red and blue can change places here.
    }
    static uint32_t texel16(uint32_t v,int format) {
        static const Tables none;
        const uint8_t p[2]={uint8_t(v),uint8_t(v>>8)};
        return texel(p,format,none,none.ncc[0]);
    }
    bool fetch(int buffer,std::vector<uint32_t> &to) {
        flush();
        D3DLOCKED_RECT l;
        if (FAILED(device->GetRenderTargetData(picture(buffer),memory)) || FAILED(memory->LockRect(&l,nullptr,D3DLOCK_READONLY))) return false;
        to.resize(size_t(width)*height);
        for (int y=0;y<height;y++) memcpy(&to[size_t(y)*width],static_cast<char *>(l.pBits)+y*l.Pitch,width*4);
        memory->UnlockRect();
        return true;
    }
    void store(int buffer,const std::vector<uint32_t> &from,const RECT &r) {
        D3DLOCKED_RECT l;
        if (IsRectEmpty(&r) || FAILED(memory->LockRect(&l,nullptr,0))) return;
        for (int y=r.top;y<r.bottom;y++) memcpy(static_cast<char *>(l.pBits)+y*l.Pitch+r.left*4,&from[size_t(y)*width+r.left],(r.right-r.left)*4);
        memory->UnlockRect();
        const POINT p={r.left,r.top};
        device->UpdateSurface(memory,&r,picture(buffer),&p);
        frontDrawn |= buffer==BUFFER_FRONT;
    }
    bool fetchDepth(std::vector<float> &to) { flush(); return readDepth(to); }
    bool readDepth(std::vector<float> &to) {
        D3DLOCKED_RECT l;
        if (FAILED(deep->LockRect(&l,nullptr,D3DLOCK_READONLY))) return false;
        to.resize(size_t(width)*height);
        for (int y=0;y<height;y++) memcpy(&to[size_t(y)*width],static_cast<char *>(l.pBits)+y*l.Pitch,width*4);
        deep->UnlockRect();
        return true;
    }
    void storeDepth(const std::vector<float> &from,const RECT &r) {
        D3DLOCKED_RECT l;
        if (IsRectEmpty(&r) || FAILED(deep->LockRect(&l,&r,0))) return;
        for (int y=r.top;y<r.bottom;y++) memcpy(static_cast<char *>(l.pBits)+(y-r.top)*l.Pitch,&from[size_t(y)*width+r.left],(r.right-r.left)*4);
        deep->UnlockRect();
    }
    uint32_t reordered(uint32_t v) const {
        if (state.lfbOrder&1) v=__builtin_bswap32(v);
        return state.lfbOrder&2 ? v<<16|v>>16 : v;
    }
    static bool deepMode(int mode) { return mode>=LFB_565_DEPTH && mode<=LFB_ZA16; }
    static int bytesOf(int mode) { return mode==LFB_888 || mode==LFB_8888 || (mode>=LFB_565_DEPTH && mode<=LFB_1555_DEPTH) ? 4 : 2; }
    static bool known(int mode) { return mode<=LFB_1555 || mode==LFB_888 || mode==LFB_8888 || deepMode(mode); }
    static uint32_t pixel(const void *row,int x,int bytes) {
        uint32_t v=0;
        memcpy(&v,static_cast<const char *>(row)+x*bytes,bytes);
        return v;
    }
    bool lock(int type,int buffer,int mode,int origin,bool pipeline,GrLfbInfo *info) {
        const bool write=type&1;
        auto &l=locks[write];
        if (!device || !info || l.on) return false;
        const bool aux=buffer>=BUFFER_AUX && buffer<=BUFFER_ALPHA;
        if (aux) mode=LFB_ZA16;
        else if (!write || mode==LFB_ANY) mode=LFB_565;
        if (!known(mode)) return false;
        if (origin==ORIGIN_ANY) origin=ORIGIN_UPPER;
        const int bytes=bytesOf(mode);
        l.stride=(width<=1024 ? 1024 : 2048)*bytes;
        l.buffer=buffer;
        l.mode=mode;
        l.pipeline=write && pipeline && mode!=LFB_ZA16;
        l.origin=origin;
        l.alpha=aux && buffer!=BUFFER_DEPTH && alphaPlane(); // Depth and alpha share this memory.
        l.bits.assign(size_t(l.stride)/4*height,0);
        if ((mode!=LFB_ZA16 || l.alpha) && !fetch(l.alpha ? state.buffer : buffer,l.picture)) return false;
        if (((deepMode(mode) && !l.alpha) || (l.pipeline && state.depthMode!=DEPTH_OFF)) && !fetchDepth(l.depth)) return false;
        for (int y=0;y<height;y++) {
            auto row=reinterpret_cast<char *>(l.bits.data())+size_t(origin==ORIGIN_LOWER ? height-1-y : y)*l.stride;
            for (int x=0;x<width;x++) {
                const size_t at=size_t(y)*width+x;
                uint32_t v;
                if (l.alpha) v=l.picture[at]>>24;
                else if (mode==LFB_ZA16) v=depthNumber(l.depth[at]);
                else {
                    uint32_t c=l.picture[at];
                    // The same change twice leads back. For the two orders with alpha last it is another one.
                    if (state.lfbFormat==1) c=ordered(c,1);
                    v=mode==LFB_8888 || mode==LFB_888 ? c : pack(c,mode);
                    if (deepMode(mode)) v|=uint32_t(depthNumber(l.depth[at]))<<16;
                }
                memcpy(row+x*bytes,&v,bytes);
            }
        }
        if (write) l.before=l.bits;
        l.on=true;
        info->bits=l.bits.data();
        info->stride=l.stride;
        info->mode=mode;
        info->origin=origin;
        return true;
    }
    bool unlock(int type,int buffer) {
        const bool write=type&1;
        auto &l=locks[write];
        if (!device || !l.on || l.buffer!=buffer) return false;
        l.on=false;
        if (!write) return true;
        // The cards took single pixels, so only what differs goes back.
        const int bytes=bytesOf(l.mode);
        RECT all={width,height,0,0};
        const RECT open=clip();
        for (int y=0;y<height;y++) {
            const size_t start=size_t(l.origin==ORIGIN_LOWER ? height-1-y : y)*l.stride;
            auto row=reinterpret_cast<const char *>(l.bits.data())+start, old=reinterpret_cast<const char *>(l.before.data())+start;
            if (!memcmp(row,old,width*bytes)) continue;
            std::vector<uint32_t> turned[2];
            if (state.lfbOrder) for (int n=0;n<2;n++) {
                turned[n].resize((width*bytes+3)/4);
                memcpy(turned[n].data(),n ? old : row,turned[n].size()*4);
                for (auto &w : turned[n]) w=reordered(w);
                (n ? old : row)=reinterpret_cast<const char *>(turned[n].data());
            }
            all.top=std::min<LONG>(all.top,y);
            all.bottom=y+1;
            for (int x=0;x<width;x++) {
                const uint32_t v=pixel(row,x,bytes);
                if (v==pixel(old,x,bytes)) continue;
                all.left=std::min<LONG>(all.left,x);
                all.right=std::max<LONG>(all.right,x+1);
                if (l.alpha) { auto &p=l.picture[size_t(y)*width+x]; p=(p&0xffffff)|v<<24; }
                else if (l.pipeline) through(l.picture,l.depth,open,x,y,v,l.mode);
                else put(l.picture,l.depth,size_t(y)*width+x,v,l.mode);
            }
        }
        if (l.mode!=LFB_ZA16 || l.alpha) store(l.alpha ? state.buffer : buffer,l.picture,all);
        if (l.alpha) {}
        else if (l.pipeline ? state.depthMode!=DEPTH_OFF && state.depthMask : deepMode(l.mode)) storeDepth(l.depth,all);
        dirty=true;
        if (frontDrawn) show(0);
        return true;
    }
    void put(std::vector<uint32_t> &picture,std::vector<float> &depth,size_t at,uint32_t v,int mode) const {
        if (mode==LFB_ZA16) { depth[at]=depthOf(uint16_t(v)); return; }
        picture[at]=unpack(mode>=LFB_565_DEPTH ? v&0xffff : v,mode,picture[at]);
        if (deepMode(mode)) depth[at]=depthOf(uint16_t(v>>16));
    }
    // The other way in: the pixel passes the clip window, color key, tests and blending like a drawn one.
    float factor(int f,bool source,float from,float to,float alpha,float toAlpha) const {
        const float color=source ? to : from;
        switch (f) {
            case BLEND_SRC_ALPHA: return alpha;
            case BLEND_COLOR: return color;
            case BLEND_DST_ALPHA: return toAlpha;
            case BLEND_ONE: return 1;
            case BLEND_INV_SRC_ALPHA: return 1-alpha;
            case BLEND_INV_COLOR: return 1-color;
            case BLEND_INV_DST_ALPHA: return 1-toAlpha;
            case BLEND_SATURATE: return source ? std::min(alpha,1-toAlpha) : from;
        }
        return 0;
    }
    // How much fog a written pixel gets. The manual only says that its depth counts for fog. As with drawn ones, a
    // Z-buffer is taken to hold 65535/w.
    float fogAt(uint16_t z,uint32_t alpha) const {
        if ((state.fogMode&3)==FOG_ALPHA) return alpha/255.f;
        if ((state.fogMode&3)==FOG_Z) return z/65535.f;
        const float w=std::clamp(1/std::max(depthOf(z),1/65535.f),1.f,65535.f);
        int e;
        const float m=std::frexp(w,&e), at=std::min((e-1)*4+8-4/m,float(FOG_STEPS-1));
        const int i=std::min(int(at),FOG_STEPS-2);
        return (state.fog[i]+(at-i)*(state.fog[i+1]-state.fog[i]))/255;
    }
    void through(std::vector<uint32_t> &picture,std::vector<float> &depth,const RECT &open,int x,int y,uint32_t v,int mode) const {
        const size_t at=size_t(y)*width+x;
        const auto &s=state;
        const auto passes=[](int test,int a,int b) { return (a<b ? test : a==b ? test>>1 : test>>2)&1; };
        if (x<open.left || x>=open.right || y<open.top || y>=open.bottom) return;
        const bool deep=deepMode(mode), tests=s.depthMode!=DEPTH_OFF;
        // Formats without alpha or depth take the numbers that were set for them.
        const uint32_t c=unpack(deep ? v&0xffff : v,mode,uint32_t(s.lfbAlpha)<<24);
        const uint16_t z=deep ? uint16_t(v>>16) : s.lfbDepth;
        if (s.chroma && !((c^s.chromaColor)&0xffffff)) return;
        if (!passes(s.alphaTest,c>>24,s.reference)) return;
        if (tests && !passes(s.depthTest,z,depthNumber(depth[at]))) return;
        const float fog=s.fogMode&3 ? fogAt(z,c>>24) : 0;
        const bool only=s.fogMode&FOG_MULT2, own=s.fogMode&FOG_ADD2;
        uint32_t &to=picture[at];
        const bool plane=alphaPlane();
        const float alpha=(c>>24)/255.f, toAlpha=plane ? (to>>24)/255.f : 1;
        if (s.colorMask) {
            uint32_t made=to&0xff000000;
            for (int i=0;i<24;i+=8) {
                const float plain=(c>>i&255)/255.f, b=(to>>i&255)/255.f;
                float a=plain;
                if (s.fogMode&3) a=(only ? 0 : a*(1-fog))+(own ? 0 : fog*(s.fogColor>>i&255)/255.f);
                made|=uint32_t(std::clamp(a*factor(s.blend[0],true,a,b,alpha,toAlpha)+b*factor(s.blend[1],false,s.blend[1]==BLEND_SATURATE ? plain : a,b,alpha,toAlpha),0.f,1.f)*255+0.5f)<<i;
            }
            to=made;
        }
        if (plane) to=(to&0xffffff)|(s.blend[2]==BLEND_ONE ? c&0xff000000 : 0);
        if (tests && s.depthMask) depth[at]=depthOf(z);
    }
    bool readRegion(int buffer,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t stride,void *to) {
        if (!device || !to || x>uint32_t(width) || y>uint32_t(height) || w>width-x || h>height-y) return false;
        const bool aux=buffer>=BUFFER_AUX && buffer<=BUFFER_ALPHA;
        const bool plane=aux && buffer!=BUFFER_DEPTH && alphaPlane();
        std::vector<uint32_t> picture;
        std::vector<float> depth;
        if (aux && !plane ? !fetchDepth(depth) : !fetch(plane ? state.buffer : buffer,picture)) return false;
        for (uint32_t j=0;j<h;j++) for (uint32_t i=0;i<w;i++) {
            const size_t at=size_t(y+j)*width+x+i;
            const uint16_t v=plane ? uint16_t(picture[at]>>24) : aux ? depthNumber(depth[at]) : uint16_t(pack(picture[at],LFB_565));
            memcpy(static_cast<char *>(to)+size_t(j)*stride+i*2,&v,2);
        }
        return true;
    }
    // Runs of a count and a color with 16 bits each, over all rows. The manual names both words and says that
    // counts below zero are ignored. The rest is not described.
    static std::vector<uint16_t> unpackRuns(const int16_t *from,size_t pixels) {
        std::vector<uint16_t> to;
        to.reserve(pixels);
        for (size_t n=0;to.size()<pixels && n<pixels;n++) {
            int16_t count;
            uint16_t color;
            memcpy(&count,from+n*2,2);
            memcpy(&color,from+n*2+1,2);
            if (count>0) to.insert(to.end(),std::min(size_t(count),pixels-to.size()),color);
        }
        to.resize(pixels);
        return to;
    }
    bool writeRegion(int buffer,uint32_t x,uint32_t y,int mode,uint32_t w,uint32_t h,int stride,const void *from,bool pipeline=false) {
        if (!device || !from || x>uint32_t(width) || y>uint32_t(height)) return false;
        std::vector<uint16_t> unpacked;
        if (mode==LFB_RLE16) {
            unpacked=unpackRuns(static_cast<const int16_t *>(from),size_t(w)*h);
            from=unpacked.data();
            stride=int(w)*2;
            mode=LFB_565;
        }
        if (!known(mode)) return false;
        w=std::min<uint32_t>(w,width-x);
        h=std::min<uint32_t>(h,height-y);
        std::vector<uint32_t> picture;
        std::vector<float> depth;
        pipeline&=mode!=LFB_ZA16;
        if ((mode!=LFB_ZA16 && !fetch(buffer,picture)) || ((deepMode(mode) || (pipeline && state.depthMode!=DEPTH_OFF)) && !fetchDepth(depth))) return false;
        const RECT open=clip();
        const int bytes=bytesOf(mode);
        for (uint32_t j=0;j<h;j++) for (uint32_t i=0;i<w;i++) {
            const uint32_t v=pixel(static_cast<const char *>(from)+ptrdiff_t(j)*stride,i,bytes);
            if (pipeline) through(picture,depth,open,x+i,y+j,v,mode);
            else put(picture,depth,size_t(y+j)*width+x+i,v,mode);
        }
        const RECT r={LONG(x),LONG(y),LONG(x+w),LONG(y+h)};
        if (mode!=LFB_ZA16) store(buffer,picture,r);
        if (pipeline ? state.depthMode!=DEPTH_OFF && state.depthMask : deepMode(mode)) storeDepth(depth,r);
        dirty=true;
        if (frontDrawn) show(0);
        return true;
    }
    // How bright each step of a color is, from 0 to 1
    template<class F> void gamma(F f) {
        if (!device) return;
        D3DGAMMARAMP ramp;
        WORD *const parts[]={ramp.red,ramp.green,ramp.blue};
        for (int n=0;n<3;n++) for (int i=0;i<256;i++) parts[n][i]=WORD(std::clamp(f(n,i),0.,1.)*65535+0.5);
        device->SetGammaRamp(0,0,&ramp);
    }
};
Glide glide;
}

