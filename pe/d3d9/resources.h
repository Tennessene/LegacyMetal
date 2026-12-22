#pragma once

// Resources that several devices of this program use at once, by the handle that the first one got. Other
// programs cannot open them.
struct Shared {
    uint32_t id, format, usage, width, height, depth, levels, kind;
    LONG uses;
    std::shared_ptr<std::vector<BYTE>> bytes; // For buffers
    HANDLE handle() const { return HANDLE(uintptr_t(0x40000002u|id<<2)); }
    bool like(const Shared &o) const {
        return format==o.format && usage==o.usage && width==o.width && height==o.height && depth==o.depth && levels==o.levels && kind==o.kind;
    }
    inline static std::vector<Shared> all;
    static Shared *find(uint32_t id) { for (auto &s : all) if (s.id==id) return &s; return nullptr; }
    // True when the last user is gone.
    static bool drop(uint32_t id) {
        auto s=find(id);
        if (!s) return true;
        if (--s->uses) return false;
        all.erase(all.begin()+(s-all.data()));
        return true;
    }
};
// What draws need to know of a texture, whatever its kind.
struct Sampled {
    uint32_t id=0;
    DWORD lod=0;
    const DWORD usage;
    const D3DPOOL pool;
    bool stale=false; // Automatic levels have to be made again
    bool palette=false; // Its pixels are numbers of colors
    uint32_t dyed=~0u; // The version of the palette that the texture was made with
    virtual void dye(const PALETTEENTRY *)=0;
    Sampled(const D3DSURFACE_DESC &d) : usage(d.Usage), pool(d.Pool) {}
    virtual ~Sampled() {}
    virtual void use()=0;
    virtual void unuse()=0;
    virtual IDirect3DBaseTexture9 *com()=0;
    bool automatic() const { return usage & D3DUSAGE_AUTOGENMIPMAP; }
};
// Levels of flat and cube textures are surfaces that share the references of their texture.
// A cube lists all levels of its first face, then those of the next.
template<class Derived,class Stubs,class Base,D3DRESOURCETYPE type>
struct TextureOf : Child<Derived,Stubs>, Sampled {
    UINT levels=0; // As the program sees them
    TextureOf(Device *owner,const D3DSURFACE_DESC &d) : Child<Derived,Stubs>(owner), Sampled(d) {}
    void use() override { Child<Derived,Stubs>::use(); }
    void unuse() override { Child<Derived,Stubs>::unuse(); }
    IDirect3DBaseTexture9 *com() override { return this; }
    bool blocksReset() const { return pool==D3DPOOL_DEFAULT; }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DResource9 && wanted!=IID_IDirect3DBaseTexture9 && wanted!=Derived::iid()) return E_NOINTERFACE;
        *out=static_cast<Base *>(this);
        this->AddRef();
        return S_OK;
    }
    D3DRESOURCETYPE WINAPI GetType() override { return type; }
    DWORD WINAPI SetPriority(DWORD) override { return 0; }
    DWORD WINAPI GetPriority() override { return 0; }
    void WINAPI PreLoad() override {}
    KEEPS_NOTES
    DWORD WINAPI SetLOD(DWORD level) override {
        const DWORD old=lod;
        if (pool==D3DPOOL_MANAGED) lod=std::min<DWORD>(level,levels-1);
        return old;
    }
    DWORD WINAPI GetLOD() override { return lod; }
    DWORD WINAPI GetLevelCount() override { return levels; }
    HRESULT WINAPI SetAutoGenFilterType(D3DTEXTUREFILTERTYPE f) override { return f==D3DTEXF_NONE ? D3DERR_INVALIDCALL : D3D_OK; }
    D3DTEXTUREFILTERTYPE WINAPI GetAutoGenFilterType() override { return D3DTEXF_LINEAR; }
    void WINAPI GenerateMipSubLevels() override { stale=this->automatic(); }
};
struct Texture : TextureOf<Texture,Direct3DTexture9Stubs,IDirect3DTexture9,D3DRTYPE_TEXTURE> {
    static constexpr uint32_t kind=GPU_FLAT_TEXTURE, faces=1;
    static REFIID iid() { return IID_IDirect3DTexture9; }
    std::vector<Surface *> surfaces;
    void dye(const PALETTEENTRY *p) override { for (auto s : surfaces) s->dye(p); }
    Texture(Device *owner,const Format *format,const D3DSURFACE_DESC &desc,UINT count,const Origin &);
    ~Texture();
    Surface *at(UINT level) { return level<levels ? surfaces[level] : nullptr; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DSURFACE_DESC *out) override { return at(level) ? at(level)->GetDesc(out) : D3DERR_INVALIDCALL; }
    HRESULT WINAPI GetSurfaceLevel(UINT level,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        if ((*out=at(level))) (*out)->AddRef();
        return *out ? D3D_OK : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI LockRect(UINT level,D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override {
        return at(level) ? at(level)->LockRect(out,rect,flags) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI UnlockRect(UINT level) override { return at(level) ? at(level)->UnlockRect() : D3DERR_INVALIDCALL; }
    HRESULT WINAPI AddDirtyRect(const RECT *) override { return D3D_OK; } // Every write reaches Metal at once
};
struct CubeTexture : TextureOf<CubeTexture,Direct3DCubeTexture9Stubs,IDirect3DCubeTexture9,D3DRTYPE_CUBETEXTURE> {
    static constexpr uint32_t kind=GPU_CUBE, faces=6;
    static REFIID iid() { return IID_IDirect3DCubeTexture9; }
    std::vector<Surface *> surfaces;
    void dye(const PALETTEENTRY *p) override { for (auto s : surfaces) s->dye(p); }
    CubeTexture(Device *owner,const Format *format,const D3DSURFACE_DESC &desc,UINT count,const Origin &);
    ~CubeTexture();
    Surface *at(DWORD face,UINT level) { return face<6 && level<levels ? surfaces[face*levels+level] : nullptr; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DSURFACE_DESC *out) override { return at(0,level) ? at(0,level)->GetDesc(out) : D3DERR_INVALIDCALL; }
    HRESULT WINAPI GetCubeMapSurface(D3DCUBEMAP_FACES face,UINT level,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        if ((*out=at(face,level))) (*out)->AddRef();
        return *out ? D3D_OK : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI LockRect(D3DCUBEMAP_FACES face,UINT level,D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override {
        return at(face,level) ? at(face,level)->LockRect(out,rect,flags) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI UnlockRect(D3DCUBEMAP_FACES face,UINT level) override { return at(face,level) ? at(face,level)->UnlockRect() : D3DERR_INVALIDCALL; }
    HRESULT WINAPI AddDirtyRect(D3DCUBEMAP_FACES,const RECT *) override { return D3D_OK; }
};
struct VolumeTexture;
struct Volume : Direct3DVolume9Stubs {
    virtual ~Volume() {}
    KEEPS_NOTES
    VolumeTexture *const texture;
    const Format *const format;
    const D3DVOLUME_DESC desc;
    const uint32_t level;
    const LONG row, slice;
    std::vector<BYTE> memory;
    D3DBOX held{};
    bool locked=false, write=false;
    Volume(VolumeTexture *owner,const Format *f,const D3DVOLUME_DESC &d,uint32_t n)
        : texture(owner), format(f), desc(d), level(n), row(gpu_row(f->memory(),d.Width)), slice(row*gpu_rows(f->gpu,d.Height)), memory(slice*d.Depth) {}
    ULONG WINAPI AddRef() override;
    ULONG WINAPI Release() override;
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DVolume9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DVolume9 *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT WINAPI GetDevice(IDirect3DDevice9 **out) override;
    HRESULT WINAPI GetContainer(REFIID wanted,void **out) override;
    HRESULT WINAPI GetDesc(D3DVOLUME_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=desc;
        return D3D_OK;
    }
    HRESULT WINAPI LockBox(D3DLOCKED_BOX *out,const D3DBOX *box,DWORD flags) override;
    HRESULT WINAPI UnlockBox() override;
    void dye(const PALETTEENTRY *);
    void send(const D3DBOX &); // From the memory here to the texture
};
struct VolumeTexture : TextureOf<VolumeTexture,Direct3DVolumeTexture9Stubs,IDirect3DVolumeTexture9,D3DRTYPE_VOLUMETEXTURE> {
    static REFIID iid() { return IID_IDirect3DVolumeTexture9; }
    std::vector<Volume *> volumes;
    void dye(const PALETTEENTRY *p) override { for (auto v : volumes) v->dye(p); }
    VolumeTexture(Device *owner,const Format *format,const D3DSURFACE_DESC &desc,UINT depth,UINT count,const Origin &);
    ~VolumeTexture();
    Volume *at(UINT level) { return level<levels ? volumes[level] : nullptr; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DVOLUME_DESC *out) override { return at(level) ? at(level)->GetDesc(out) : D3DERR_INVALIDCALL; }
    HRESULT WINAPI GetVolumeLevel(UINT level,IDirect3DVolume9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        if ((*out=at(level))) (*out)->AddRef();
        return *out ? D3D_OK : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI LockBox(UINT level,D3DLOCKED_BOX *out,const D3DBOX *box,DWORD flags) override {
        return at(level) ? at(level)->LockBox(out,box,flags) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI UnlockBox(UINT level) override { return at(level) ? at(level)->UnlockBox() : D3DERR_INVALIDCALL; }
    HRESULT WINAPI AddDirtyBox(const D3DBOX *) override { return D3D_OK; }
};
static Sampled *sampledOf(IDirect3DBaseTexture9 *t) {
    if (!t) return nullptr;
    switch (t->GetType()) {
        case D3DRTYPE_CUBETEXTURE: return static_cast<CubeTexture *>(t);
        case D3DRTYPE_VOLUMETEXTURE: return static_cast<VolumeTexture *>(t);
        default: return static_cast<Texture *>(t);
    }
}

// Vertex and index buffers. The program always writes to memory here, and what it wrote
// is sent when it unlocks.
template<class Derived,class Base,class Desc>
struct Memory : Child<Derived,Base> {
    Desc desc;
    uint32_t id;
    const std::shared_ptr<std::vector<BYTE>> store; // Several devices can share it
    std::vector<BYTE> &bytes;
    UINT from=0, to=0;
    DWORD mode=0;
    LONG locks=0;
    bool ahead=false; // Metal wrote the buffer, and the memory here does not have it yet
    void current();

    Memory(Device *owner,const Desc &d,const Origin &);
    ~Memory();
    bool blocksReset() const { return desc.Pool==D3DPOOL_DEFAULT; }
    DWORD WINAPI SetPriority(DWORD) override { return 0; }
    DWORD WINAPI GetPriority() override { return 0; }
    void WINAPI PreLoad() override {}
    KEEPS_NOTES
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
        if (asked==GPU_DISCARD) ahead=false;
        else current();
        locks++;
        *out=bytes.data()+offset;
        return D3D_OK;
    }
    HRESULT WINAPI Unlock() override;
};
struct VertexBuffer : Memory<VertexBuffer,Direct3DVertexBuffer9Stubs,D3DVERTEXBUFFER_DESC> {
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
struct IndexBuffer : Memory<IndexBuffer,Direct3DIndexBuffer9Stubs,D3DINDEXBUFFER_DESC> {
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

struct Declaration : Child<Declaration,Direct3DVertexDeclaration9Stubs> {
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
struct VertexShader : Shader<VertexShader,Direct3DVertexShader9Stubs> {
    using Shader::Shader;
    static REFIID iid() { return IID_IDirect3DVertexShader9; }
};
struct PixelShader : Shader<PixelShader,Direct3DPixelShader9Stubs> {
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
