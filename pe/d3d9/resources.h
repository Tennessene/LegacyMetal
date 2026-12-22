#pragma once

// A 2D texture. Its levels are surfaces that share its references.
struct Texture final : Child<Texture,Direct3DTexture9Stubs> {
    const DWORD usage;
    const D3DPOOL pool;
    uint32_t id=0;
    DWORD lod=0;
    std::vector<Surface *> levels;

    Texture(Device *owner,const Format *format,const D3DSURFACE_DESC &desc,UINT count);
    ~Texture();
    bool blocksReset() const { return pool==D3DPOOL_DEFAULT; }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DResource9 && wanted!=IID_IDirect3DBaseTexture9 && wanted!=IID_IDirect3DTexture9)
            return E_NOINTERFACE;
        *out=static_cast<IDirect3DTexture9 *>(this);
        AddRef();
        return S_OK;
    }
    D3DRESOURCETYPE WINAPI GetType() override { return D3DRTYPE_TEXTURE; }
    DWORD WINAPI SetPriority(DWORD) override { return 0; }
    DWORD WINAPI GetPriority() override { return 0; }
    void WINAPI PreLoad() override {}
    DWORD WINAPI SetLOD(DWORD level) override {
        const DWORD old=lod;
        if (pool==D3DPOOL_MANAGED) lod=std::min<DWORD>(level,levels.size()-1);
        return old;
    }
    DWORD WINAPI GetLOD() override { return lod; }
    DWORD WINAPI GetLevelCount() override { return levels.size(); }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DSURFACE_DESC *out) override {
        return level<levels.size() ? levels[level]->GetDesc(out) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI GetSurfaceLevel(UINT level,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (level>=levels.size()) return D3DERR_INVALIDCALL;
        levels[level]->AddRef();
        *out=levels[level];
        return D3D_OK;
    }
    HRESULT WINAPI LockRect(UINT level,D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override {
        return level<levels.size() ? levels[level]->LockRect(out,rect,flags) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI UnlockRect(UINT level) override { return level<levels.size() ? levels[level]->UnlockRect() : D3DERR_INVALIDCALL; }
    HRESULT WINAPI AddDirtyRect(const RECT *) override { return D3D_OK; } // Every write reaches Metal at once
};

// Vertex and index buffers. The program always writes to memory here, and what it wrote
// is sent when it unlocks.
template<class Derived,class Base,class Desc>
struct Memory : Child<Derived,Base> {
    Desc desc;
    uint32_t id;
    std::vector<BYTE> bytes;
    UINT from=0, to=0;
    DWORD mode=0;
    LONG locks=0;

    Memory(Device *owner,const Desc &d);
    ~Memory();
    bool blocksReset() const { return desc.Pool==D3DPOOL_DEFAULT; }
    DWORD WINAPI SetPriority(DWORD) override { return 0; }
    DWORD WINAPI GetPriority() override { return 0; }
    void WINAPI PreLoad() override {}
    D3DRESOURCETYPE WINAPI GetType() override { return desc.Type; }
    HRESULT WINAPI GetDesc(Desc *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=desc;
        return D3D_OK;
    }
    HRESULT WINAPI Lock(UINT offset,UINT size,void **out,DWORD flags) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (offset>=desc.Size) return D3DERR_INVALIDCALL;
        const UINT end=size ? offset+std::min(size,desc.Size-offset) : desc.Size;
        if (!(desc.Usage & D3DUSAGE_DYNAMIC)) flags&=~(D3DLOCK_DISCARD|D3DLOCK_NOOVERWRITE);
        const DWORD asked=flags & D3DLOCK_DISCARD ? GPU_DISCARD : flags & D3DLOCK_NOOVERWRITE ? GPU_APPEND : 0;
        if (!(flags & D3DLOCK_READONLY)) {
            // Nested locks are sent together, with the most careful of their modes.
            if (from==to) { from=offset; to=end; mode=asked; }
            else { from=std::min(from,offset); to=std::max(to,end); if (mode!=asked) mode=0; }
        }
        locks++;
        *out=bytes.data()+offset;
        return D3D_OK;
    }
    HRESULT WINAPI Unlock() override;
};
struct VertexBuffer final : Memory<VertexBuffer,Direct3DVertexBuffer9Stubs,D3DVERTEXBUFFER_DESC> {
    using Memory::Memory;
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DResource9 && wanted!=IID_IDirect3DVertexBuffer9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DVertexBuffer9 *>(this);
        AddRef();
        return S_OK;
    }
};
struct IndexBuffer final : Memory<IndexBuffer,Direct3DIndexBuffer9Stubs,D3DINDEXBUFFER_DESC> {
    using Memory::Memory;
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DResource9 && wanted!=IID_IDirect3DIndexBuffer9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DIndexBuffer9 *>(this);
        AddRef();
        return S_OK;
    }
};

struct Declaration final : Child<Declaration,Direct3DVertexDeclaration9Stubs> {
    std::vector<D3DVERTEXELEMENT9> elements; // Without the end marker
    Declaration(Device *owner,std::vector<D3DVERTEXELEMENT9> list) : Child(owner), elements(std::move(list)) {}
    bool blocksReset() const { return false; }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DVertexDeclaration9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DVertexDeclaration9 *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT WINAPI GetDeclaration(D3DVERTEXELEMENT9 *out,UINT *count) override {
        if (!count) return D3DERR_INVALIDCALL;
        *count=elements.size()+1;
        if (!out) return D3D_OK;
        std::copy(elements.begin(),elements.end(),out);
        out[elements.size()]=D3DDECL_END();
        return D3D_OK;
    }
};
template<class Derived,class Base>
struct Shader : Child<Derived,Base> {
    const std::vector<DWORD> code;
    const uint32_t id;
    const dxso::Program program;
    Shader(Device *owner,std::vector<DWORD> tokens,dxso::Program parsed);
    ~Shader();
    bool blocksReset() const { return false; }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=Derived::iid()) return E_NOINTERFACE;
        *out=static_cast<Base *>(this);
        this->AddRef();
        return S_OK;
    }
    HRESULT WINAPI GetFunction(void *out,UINT *size) override {
        if (!size) return D3DERR_INVALIDCALL;
        const UINT bytes=code.size()*4;
        if (out) {
            if (*size<bytes) return D3DERR_INVALIDCALL;
            memcpy(out,code.data(),bytes);
        }
        *size=bytes;
        return D3D_OK;
    }
};
struct VertexShader final : Shader<VertexShader,Direct3DVertexShader9Stubs> {
    using Shader::Shader;
    static REFIID iid() { return IID_IDirect3DVertexShader9; }
};
struct PixelShader final : Shader<PixelShader,Direct3DPixelShader9Stubs> {
    using Shader::Shader;
    static REFIID iid() { return IID_IDirect3DPixelShader9; }
};
// The layout that a flexible vertex format stands for.
static std::vector<D3DVERTEXELEMENT9> elementsOf(DWORD fvf) {
    std::vector<D3DVERTEXELEMENT9> list;
    WORD at=0;
    auto add=[&](BYTE type,WORD size,BYTE usage,BYTE index=0) {
        list.push_back({0,at,type,D3DDECLMETHOD_DEFAULT,usage,index});
        at+=size;
    };
    const DWORD position=fvf & D3DFVF_POSITION_MASK;
    if (position==D3DFVF_XYZRHW) add(D3DDECLTYPE_FLOAT4,16,D3DDECLUSAGE_POSITIONT);
    else if (position==D3DFVF_XYZW) add(D3DDECLTYPE_FLOAT4,16,D3DDECLUSAGE_POSITION);
    else if (position) add(D3DDECLTYPE_FLOAT3,12,D3DDECLUSAGE_POSITION);
    if (position>=D3DFVF_XYZB1 && position<=D3DFVF_XYZB5) {
        DWORD weights=(position-D3DFVF_XYZB1)/2+1;
        const bool bytes=fvf & D3DFVF_LASTBETA_UBYTE4, color=fvf & D3DFVF_LASTBETA_D3DCOLOR;
        const bool indices=bytes || color || weights==5;
        if (indices) weights--;
        if (weights) add(D3DDECLTYPE_FLOAT1+weights-1,weights*4,D3DDECLUSAGE_BLENDWEIGHT);
        if (indices) add(bytes ? D3DDECLTYPE_UBYTE4 : color ? D3DDECLTYPE_D3DCOLOR : D3DDECLTYPE_FLOAT1,4,D3DDECLUSAGE_BLENDINDICES);
    }
    if (fvf & D3DFVF_NORMAL) add(D3DDECLTYPE_FLOAT3,12,D3DDECLUSAGE_NORMAL);
    if (fvf & D3DFVF_PSIZE) add(D3DDECLTYPE_FLOAT1,4,D3DDECLUSAGE_PSIZE);
    if (fvf & D3DFVF_DIFFUSE) add(D3DDECLTYPE_D3DCOLOR,4,D3DDECLUSAGE_COLOR);
    if (fvf & D3DFVF_SPECULAR) add(D3DDECLTYPE_D3DCOLOR,4,D3DDECLUSAGE_COLOR,1);
    const DWORD coords=std::min<DWORD>((fvf & D3DFVF_TEXCOUNT_MASK)>>D3DFVF_TEXCOUNT_SHIFT,8);
    for (DWORD i=0;i<coords;i++) {
        static constexpr BYTE floats[]={2,3,4,1};
        const BYTE n=floats[fvf>>(16+i*2)&3];
        add(D3DDECLTYPE_FLOAT1+n-1,n*4,D3DDECLUSAGE_TEXCOORD,i);
    }
    return list;
}
