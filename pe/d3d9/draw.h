#pragma once

// Everything the program sets for a draw, apart from render states.
struct Drawing {
    struct Stream { VertexBuffer *buffer; UINT offset, stride, frequency; };
    Stream streams[GPU_STREAMS]{};
    IndexBuffer *indices=nullptr;
    Declaration *declaration=nullptr;
    DWORD fvf=0;
    std::vector<std::pair<DWORD,Declaration *>> known; // Layouts made from vertex formats
    Sampled *textures[GPU_ALL_SAMPLERS]{};
    DWORD stages[GPU_STAGES][33], samplers[GPU_ALL_SAMPLERS][14];
    // The vertex samplers have numbers of their own and come after the others here.
    static DWORD samplerAt(DWORD stage) {
        if (stage<GPU_SAMPLERS) return stage;
        return stage-D3DVERTEXTEXTURESAMPLER0<4 ? stage-D3DVERTEXTEXTURESAMPLER0+GPU_SAMPLERS : DWORD(GPU_ALL_SAMPLERS);
    }
    VertexShader *vertex=nullptr;
    PixelShader *pixel=nullptr;
    // Shader constants of the vertex and the pixel stage. Changed ones are sent with the next draw.
    struct Constants {
        float floats[GPU_FLOAT_ROWS][4];
        int integers[GPU_INTEGER_ROWS][4];
        DWORD flags[GPU_FLAG_WORDS];
        UINT rows=256, integerRows=16; // More for a device that processes vertices in software
        UINT from, to; // Changed rows
        bool newIntegers, newFlags;
        void all() { from=0; to=rows; newIntegers=newFlags=true; }
    } constants[2];
    // View, projection, eight for textures, then all world matrices.
    enum { WORLD=10, TRANSFORMS=WORLD+GPU_WORLD_COUNT };
    D3DMATRIX transforms[TRANSFORMS];
    UINT worldFrom=0, worldTo=GPU_WORLD_COUNT; // World matrices that changed since they were sent for blending
    void changed(int slot) {
        if (slot<WORLD) return;
        const UINT n=slot-WORLD;
        if (worldFrom==worldTo) { worldFrom=n; worldTo=n+1; }
        else { worldFrom=std::min(worldFrom,n); worldTo=std::max(worldTo,n+1); }
    }
    D3DMATERIAL9 material;
    // Lights by the program's own numbers, which can be any. A light can be on before it is set.
    struct Light { DWORD index; D3DLIGHT9 light; BOOL on; };
    std::vector<Light> lights;
    float planes[6][4];
    // Shaders that hand on finished values, by what they hand on
    struct Passage { std::vector<uint32_t> usages; VertexShader *shader; Declaration *layout; };
    std::vector<Passage> passages;
    Light *light(DWORD index) {
        for (auto &l : lights) if (l.index==index) return &l;
        return nullptr;
    }
    Light &made(DWORD index) {
        if (auto l=light(index)) return *l;
        // A white light along +z, as documented for one that was only switched on.
        Light fresh{index,{},FALSE};
        fresh.light.Type=D3DLIGHT_DIRECTIONAL;
        fresh.light.Diffuse={1,1,1,0};
        fresh.light.Direction={0,0,1};
        lights.push_back(fresh);
        return lights.back();
    }

    static int slotOf(D3DTRANSFORMSTATETYPE type) {
        const DWORD t=type;
        return t==D3DTS_VIEW ? 0 : t==D3DTS_PROJECTION ? 1 : t>=16 && t<24 ? int(t-14) : t>=256 && t<256+GPU_WORLD_COUNT ? int(t-256+WORLD) : -1;
    }
    void defaults() {
        memset(stages,0,sizeof stages);
        memset(samplers,0,sizeof samplers);
        for (DWORD i=0;i<GPU_STAGES;i++) {
            auto &s=stages[i];
            s[D3DTSS_COLOROP]=i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
            s[D3DTSS_ALPHAOP]=i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
            s[D3DTSS_COLORARG1]=s[D3DTSS_ALPHAARG1]=D3DTA_TEXTURE;
            s[D3DTSS_COLORARG2]=s[D3DTSS_ALPHAARG2]=s[D3DTSS_COLORARG0]=s[D3DTSS_ALPHAARG0]=s[D3DTSS_RESULTARG]=D3DTA_CURRENT;
            s[D3DTSS_TEXCOORDINDEX]=i;
        }
        for (auto &p : samplers) {
            p[D3DSAMP_ADDRESSU]=p[D3DSAMP_ADDRESSV]=p[D3DSAMP_ADDRESSW]=D3DTADDRESS_WRAP;
            p[D3DSAMP_MAGFILTER]=p[D3DSAMP_MINFILTER]=D3DTEXF_POINT;
            p[D3DSAMP_MAXANISOTROPY]=1;
        }
        memset(transforms,0,sizeof transforms);
        for (auto &t : transforms) for (int i=0;i<4;i++) t.m[i][i]=1;
        worldFrom=0;
        worldTo=GPU_WORLD_COUNT;
        material={};
        lights.clear();
        memset(planes,0,sizeof planes);
        for (auto &s : streams) s.frequency=1;
        for (auto &c : constants) {
            memset(c.floats,0,sizeof c.floats);
            memset(c.integers,0,sizeof c.integers);
            memset(c.flags,0,sizeof c.flags);
            c.all();
        }
    }
    template<class T> static void swap(T *&slot,T *next) {
        if (next) next->use();
        if (slot) slot->unuse();
        slot=next;
    }
    void release() {
        for (auto &s : streams) { swap<VertexBuffer>(s.buffer,nullptr); s={}; }
        for (auto &t : textures) swap<Sampled>(t,nullptr);
        swap<IndexBuffer>(indices,nullptr);
        swap<Declaration>(declaration,nullptr);
        swap<VertexShader>(vertex,nullptr);
        swap<PixelShader>(pixel,nullptr);
        fvf=0;
        for (auto &k : known) k.second->unuse();
        known.clear();
        for (auto &p : passages) { p.shader->unuse(); p.layout->unuse(); }
        passages.clear();
    }
};
static D3DMATRIX product(const D3DMATRIX &a,const D3DMATRIX &b) {
    D3DMATRIX out;
    for (int i=0;i<4;i++) for (int j=0;j<4;j++) {
        out.m[i][j]=0;
        for (int k=0;k<4;k++) out.m[i][j]+=a.m[i][k]*b.m[k][j];
    }
    return out;
}
static bool inverse(const D3DMATRIX &from,D3DMATRIX &to) {
    double a[4][8]{};
    for (int i=0;i<4;i++) { for (int j=0;j<4;j++) a[i][j]=from.m[i][j]; a[i][4+i]=1; }
    for (int c=0;c<4;c++) {
        int best=c;
        for (int r=c+1;r<4;r++) if (fabs(a[r][c])>fabs(a[best][c])) best=r;
        if (fabs(a[best][c])<1e-30) return false;
        for (int j=0;j<8;j++) std::swap(a[c][j],a[best][j]);
        const double by=a[c][c];
        for (int j=0;j<8;j++) a[c][j]/=by;
        for (int r=0;r<4;r++) if (r!=c) { const double f=a[r][c]; for (int j=0;j<8;j++) a[r][j]-=f*a[c][j]; }
    }
    for (int i=0;i<4;i++) for (int j=0;j<4;j++) to.m[i][j]=float(a[i][4+j]);
    return true;
}
static void colorOf(D3DCOLOR c,float *out) {
    for (int i=0;i<4;i++) out[i]=float(c>>(i==3 ? 24 : 16-8*i)&255)/255;
}
