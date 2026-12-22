#pragma once

// Everything the program sets for a draw, apart from render states.
struct Drawing {
    struct Stream { VertexBuffer *buffer; UINT offset, stride, frequency; };
    Stream streams[GPU_STREAMS]{};
    IndexBuffer *indices=nullptr;
    Declaration *declaration=nullptr;
    DWORD fvf=0;
    std::vector<std::pair<DWORD,Declaration *>> known; // Layouts made from vertex formats
    Texture *textures[GPU_STAGES]{};
    DWORD stages[GPU_STAGES][33], samplers[GPU_STAGES][14];
    // View, projection, eight for textures, then four world matrices.
    D3DMATRIX transforms[14];
    D3DMATERIAL9 material;

    static int slotOf(D3DTRANSFORMSTATETYPE type) {
        const DWORD t=type;
        return t==D3DTS_VIEW ? 0 : t==D3DTS_PROJECTION ? 1 : t>=16 && t<24 ? int(t-14) : t>=256 && t<260 ? int(t-246) : -1;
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
            auto &p=samplers[i];
            p[D3DSAMP_ADDRESSU]=p[D3DSAMP_ADDRESSV]=p[D3DSAMP_ADDRESSW]=D3DTADDRESS_WRAP;
            p[D3DSAMP_MAGFILTER]=p[D3DSAMP_MINFILTER]=D3DTEXF_POINT;
            p[D3DSAMP_MAXANISOTROPY]=1;
        }
        memset(transforms,0,sizeof transforms);
        for (auto &t : transforms) for (int i=0;i<4;i++) t.m[i][i]=1;
        material={};
    }
    template<class T> static void swap(T *&slot,T *next) {
        if (next) next->use();
        if (slot) slot->unuse();
        slot=next;
    }
    void release() {
        for (auto &s : streams) { swap<VertexBuffer>(s.buffer,nullptr); s={}; }
        for (auto &t : textures) swap<Texture>(t,nullptr);
        swap<IndexBuffer>(indices,nullptr);
        swap<Declaration>(declaration,nullptr);
        fvf=0;
        for (auto &k : known) k.second->unuse();
        known.clear();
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
static void colorOf(D3DCOLOR c,float *out) {
    for (int i=0;i<4;i++) out[i]=float(c>>(i==3 ? 24 : 16-8*i)&255)/255;
}
