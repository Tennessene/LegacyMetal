// Resources and draws of the device. Part of d3d9.cpp.

static UINT allLevels(UINT size) {
    UINT n=1;
    while (size>>n) n++;
    return n;
}
static uint32_t startTexture(Host &host,D3DPOOL pool,const Format *format,UINT w,UINT h,UINT levels,uint32_t kind,UINT depth,const Origin &from) {
    if (from.id) return from.id;
    if (pool==D3DPOOL_SYSTEMMEM || pool==D3DPOOL_SCRATCH) return 0;
    const uint32_t id=Host::newId();
    auto c=host.add<GpuCreate>(GPU_CREATE);
    c->id=id; c->format=format->gpu; c->width=w; c->height=h; c->levels=levels; c->kind=kind; c->depth=depth; c->samples=1;
    Host::charge(id,Host::sizeOf(format->gpu,w,h,depth,levels)*(kind==GPU_CUBE ? 6 : 1));
    return id;
}
template<class T> static void fillTexture(T *t,Host &host,const Format *format,const D3DSURFACE_DESC &top,UINT count,const Origin &from) {
    t->levels=count;
    t->palette=format->palette();
    const UINT real=t->automatic() ? allLevels(std::max(top.Width,top.Height)) : count;
    t->id=startTexture(host,top.Pool,format,top.Width,top.Height,real,format->depth && !format->raw ? uint32_t(GPU_SHADOW) : T::kind,1,from);
    for (uint32_t face=0;face<T::faces;face++) for (UINT i=0;i<count;i++) {
        D3DSURFACE_DESC d=top;
        d.Width=std::max(top.Width>>i,1u);
        d.Height=std::max(top.Height>>i,1u);
        t->surfaces.push_back(BORN(t->device,Surface,t->device,t,format,d,t->id,face<<8|i,from.memory));
    }
}
Texture::Texture(Device *owner,const Format *format,const D3DSURFACE_DESC &top,UINT count,const Origin &from) : TextureOf(owner,top) {
    fillTexture(this,owner->host,format,top,count,from);
}
Texture::~Texture() {
    for (auto s : surfaces) delete s;
    if (id && Shared::drop(id)) device->host.destroy(id);
}
CubeTexture::CubeTexture(Device *owner,const Format *format,const D3DSURFACE_DESC &top,UINT count,const Origin &from) : TextureOf(owner,top) {
    fillTexture(this,owner->host,format,top,count,from);
}
CubeTexture::~CubeTexture() {
    for (auto s : surfaces) delete s;
    if (id && Shared::drop(id)) device->host.destroy(id);
}
VolumeTexture::VolumeTexture(Device *owner,const Format *format,const D3DSURFACE_DESC &top,UINT depth,UINT count,const Origin &from) : TextureOf(owner,top) {
    levels=count;
    palette=format->palette();
    id=startTexture(owner->host,pool,format,top.Width,top.Height,count,GPU_VOLUME,depth,from);
    for (UINT i=0;i<count;i++)
        volumes.push_back(BORN(device,Volume,this,format,{top.Format,D3DRTYPE_VOLUME,top.Usage,pool,std::max(top.Width>>i,1u),std::max(top.Height>>i,1u),std::max(depth>>i,1u)},i));
}
VolumeTexture::~VolumeTexture() {
    for (auto v : volumes) delete v;
    if (id && Shared::drop(id)) device->host.destroy(id);
}
ULONG WINAPI Volume::AddRef() { return texture->AddRef(); }
ULONG WINAPI Volume::Release() { return texture->Release(); }
HRESULT WINAPI Volume::GetDevice(IDirect3DDevice9 **out) { return texture->GetDevice(out); }
HRESULT WINAPI Volume::GetContainer(REFIID wanted,void **out) { return texture->QueryInterface(wanted,out); }
HRESULT WINAPI Volume::LockBox(D3DLOCKED_BOX *out,const D3DBOX *box,DWORD flags) {
    if (!out) return D3DERR_INVALIDCALL;
    *out={};
    const D3DBOX b=box ? *box : D3DBOX{0,0,desc.Width,desc.Height,0,desc.Depth};
    const UINT n=gpu_blocks(format->gpu) ? 4 : 1;
    if (locked || (desc.Pool==D3DPOOL_DEFAULT && !(desc.Usage & D3DUSAGE_DYNAMIC)) || b.Left>=b.Right || b.Top>=b.Bottom || b.Front>=b.Back ||
        b.Right>desc.Width || b.Bottom>desc.Height || b.Back>desc.Depth || b.Left%n || b.Top%n) return D3DERR_INVALIDCALL;
    held=b;
    locked=true;
    write=!(flags & D3DLOCK_READONLY);
    silent=flags & D3DLOCK_NO_DIRTY_UPDATE;
    *out={INT(row),INT(slice),memory.data()+b.Front*slice+b.Top/n*row+b.Left/n*gpu_pixel_bytes(format->memory())};
    return D3D_OK;
}
HRESULT WINAPI Volume::UnlockBox() {
    if (!locked) return D3DERR_INVALIDCALL;
    locked=false;
    if (write && !(silent && texture->waits())) send(held);
    if (write && !silent && desc.Pool==D3DPOOL_SYSTEMMEM) dirty=both(dirty,held);
    return D3D_OK;
}
void Volume::dye(const PALETTEENTRY *colors) {
    std::vector<DWORD> out;
    for (UINT z=0;z<desc.Depth;z++) {
        dyeRows(format,colors,memory.data()+z*slice,row,desc.Width,desc.Height,out);
        texture->device->host.upload(texture->id,z<<8|level,GPU_BGRA8,{0,0,desc.Width,desc.Height},reinterpret_cast<BYTE *>(out.data()),desc.Width*4);
    }
}
void Volume::send(const D3DBOX &b) {
    if (!texture->id) return;
    if (format->palette()) { texture->dyed=~0u; return; }
    const UINT n=gpu_blocks(format->gpu) ? 4 : 1;
    for (UINT z=b.Front;z<b.Back;z++)
        uploadPixels(texture->device->host,texture->id,z<<8|level,format,{b.Left,b.Top,b.Right-b.Left,b.Bottom-b.Top},
                                     memory.data()+z*slice+b.Top/n*row+b.Left/n*gpu_pixel_bytes(format->memory()),row);
}
template<class Derived,class Base,class Desc> Memory<Derived,Base,Desc>::Memory(Device *owner,const Desc &d,const Origin &from)
    : Child<Derived,Base>(owner), desc(d), id(from.id ? from.id : Host::newId()), store(from.bytes ? from.bytes : std::make_shared<std::vector<BYTE>>(d.Size)), bytes(*store) {
    if (from.id) return;
    auto made=owner->host.template add<GpuBuffer>(GPU_BUFFER);
    made->id=id;
    made->size=d.Size;
    Host::charge(id,d.Size);
}
template<class Derived,class Base,class Desc> Memory<Derived,Base,Desc>::~Memory() { if (Shared::drop(id)) this->device->host.destroy(id); }
template<class Derived,class Base,class Desc> void Memory<Derived,Base,Desc>::current() {
    if (ahead) this->device->host.fetch(id,bytes);
    ahead=false;
}
template<class Derived,class Base,class Desc> HRESULT WINAPI Memory<Derived,Base,Desc>::Unlock() {
    if (!locks) return D3D_OK; // Windows allows it for buffers
    if (!--locks && from<to) {
        this->device->host.write(id,from,bytes.data()+from,to-from,mode);
        from=to=0;
    }
    return D3D_OK;
}

template<class Derived,class Base> Shader<Derived,Base>::Shader(Device *owner,std::vector<DWORD> tokens,dxso::Program parsed)
    : Child<Derived,Base>(owner), code(std::move(tokens)), id(Host::newId()), program(std::move(parsed)) {
    const uint32_t size=code.size()*4;
    auto made=owner->host.template add<GpuShader>(GPU_SHADER,size);
    made->id=id;
    made->pixel=!program.vertex;
    memcpy(made+1,code.data(),size);
}
template<class Derived,class Base> Shader<Derived,Base>::~Shader() { this->device->host.destroy(id); }
template<class Kind,class Interface> static HRESULT createShader(Device *device,const DWORD *code,Interface **out,bool vertex) {
    if (!code || !out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    dxso::Program p;
    static_assert(sizeof(DWORD)==4);
    // The program does not say how long its shader is. The end marks it.
    std::string why=dxso::parse(reinterpret_cast<const uint32_t *>(code),1<<20,p);
    // More than 256 constants need a device that processes vertices in software, as on Windows.
    if (why.empty() && p.vertex && p.constants>int(device->drawing.constants[0].rows)) why="more constants than the device has";
    // Whatever cannot be written is refused here and not at the first draw.
    if (why.empty() && p.vertex) dxso::vertexBody(p,{},why);
    else if (why.empty()) dxso::pixelBody(p,why);
    if (!why.empty() || p.vertex!=vertex) {
        std::fprintf(stderr,"LegacyMetal refused shader %08lx: %s\n",code[0],why.empty() ? "wrong stage" : why.c_str());
        return D3DERR_INVALIDCALL;
    }
    std::vector<DWORD> tokens(code,code+p.length);
    auto made=BORN(device,Kind,device,std::move(tokens),std::move(p));
    if (!made) return E_OUTOFMEMORY;
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateVertexShader(const DWORD *code,IDirect3DVertexShader9 **out) { return createShader<VertexShader>(this,code,out,true); }
HRESULT WINAPI Device::CreatePixelShader(const DWORD *code,IDirect3DPixelShader9 **out) { return createShader<PixelShader>(this,code,out,false); }
HRESULT WINAPI Device::SetVertexShader(IDirect3DVertexShader9 *next) {
    if (record(Kept::Vertex,0,0,nullptr,0,static_cast<VertexShader *>(next))) return D3D_OK;
    Drawing::swap(drawing.vertex,static_cast<VertexShader *>(next));
    return D3D_OK;
}
HRESULT WINAPI Device::SetPixelShader(IDirect3DPixelShader9 *next) {
    if (record(Kept::Pixel,0,0,nullptr,0,static_cast<PixelShader *>(next))) return D3D_OK;
    Drawing::swap(drawing.pixel,static_cast<PixelShader *>(next));
    return D3D_OK;
}
HRESULT WINAPI Device::GetVertexShader(IDirect3DVertexShader9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    if ((*out=drawing.vertex)) (*out)->AddRef();
    return D3D_OK;
}
HRESULT WINAPI Device::GetPixelShader(IDirect3DPixelShader9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    if ((*out=drawing.pixel)) (*out)->AddRef();
    return D3D_OK;
}
static bool inside(UINT first,UINT count,UINT most) { return first<=most && count<=most-first; }
HRESULT Device::setFloats(int stage,UINT first,const float *data,UINT count) {
    if (!data || !inside(first,count,stage ? 224 : drawing.constants[0].rows)) return D3DERR_INVALIDCALL;
    auto &c=drawing.constants[stage];
    if (!count) return D3D_OK;
    if (recording) {
        for (UINT i=0;i<count;i++) record(Kept::Floats,stage,first+i,data+i*4,16);
        return D3D_OK;
    }
    memcpy(c.floats[first],data,count*16);
    if (c.from==c.to) { c.from=first; c.to=first+count; }
    else { c.from=std::min(c.from,first); c.to=std::max(c.to,first+count); }
    return D3D_OK;
}
HRESULT Device::getFloats(int stage,UINT first,float *out,UINT count) {
    if (!out || !inside(first,count,stage ? 224 : drawing.constants[0].rows)) return D3DERR_INVALIDCALL;
    memcpy(out,drawing.constants[stage].floats[first],count*16);
    return D3D_OK;
}
HRESULT Device::setIntegers(int stage,UINT first,const int *data,UINT count) {
    if (!data || !inside(first,count,drawing.constants[stage].integerRows)) return D3DERR_INVALIDCALL;
    if (recording) {
        for (UINT i=0;i<count;i++) record(Kept::Integers,stage,first+i,data+i*4,16);
        return D3D_OK;
    }
    memcpy(drawing.constants[stage].integers[first],data,count*16);
    drawing.constants[stage].newIntegers=true;
    return D3D_OK;
}
HRESULT Device::getIntegers(int stage,UINT first,int *out,UINT count) {
    if (!out || !inside(first,count,drawing.constants[stage].integerRows)) return D3DERR_INVALIDCALL;
    memcpy(out,drawing.constants[stage].integers[first],count*16);
    return D3D_OK;
}
HRESULT Device::setFlags(int stage,UINT first,const WINBOOL *data,UINT count) {
    if (!data || !inside(first,count,drawing.constants[stage].integerRows)) return D3DERR_INVALIDCALL;
    auto &c=drawing.constants[stage];
    if (recording) {
        for (UINT i=0;i<count;i++) record(Kept::Flags,stage,first+i,data+i,4);
        return D3D_OK;
    }
    for (UINT i=0;i<count;i++) {
        auto &word=c.flags[(first+i)/32];
        const DWORD bit=1u<<(first+i)%32;
        word=data[i] ? word|bit : word & ~bit;
    }
    c.newFlags=true;
    return D3D_OK;
}
HRESULT Device::getFlags(int stage,UINT first,WINBOOL *out,UINT count) {
    if (!out || !inside(first,count,drawing.constants[stage].integerRows)) return D3DERR_INVALIDCALL;
    for (UINT i=0;i<count;i++) out[i]=drawing.constants[stage].flags[(first+i)/32]>>(first+i)%32&1;
    return D3D_OK;
}
// Rows past those that the shader reads stay marked for a later one.
void Device::sendConstants(int stage,uint32_t rows) {
    auto &c=drawing.constants[stage];
    auto send=[&](uint32_t kind,uint32_t first,uint32_t count,const void *data,uint32_t size) {
        auto to=host.add<GpuConstants>(GPU_CONSTANTS,size);
        to->pixel=stage; to->kind=kind; to->first=first; to->count=count;
        memcpy(to+1,data,size);
    };
    const UINT end=std::min<UINT>(c.to,rows);
    if (c.from<end) {
        send(GPU_FLOATS,c.from,end-c.from,c.floats[c.from],(end-c.from)*16);
        c.from=end;
        if (c.from==c.to) c.from=c.to=0;
    }
    if (c.newIntegers) send(GPU_INTEGERS,0,c.integerRows,c.integers,c.integerRows*16);
    if (c.newFlags) send(GPU_FLAGS,0,(c.integerRows+31)/32,c.flags,(c.integerRows+31)/32*4);
    c.newIntegers=c.newFlags=false;
}

static bool goodPool(D3DPOOL pool,DWORD usage) {
    return DWORD(pool)<=D3DPOOL_SCRATCH && !(pool==D3DPOOL_MANAGED && (usage & (D3DUSAGE_DYNAMIC|D3DUSAGE_RENDERTARGET)));
}
// Checks what all kinds share and settles the number of levels.
static const Format *textureFormat(UINT size,UINT least,UINT &count,DWORD usage,D3DFORMAT name,D3DPOOL pool) {
    auto format=pool==D3DPOOL_SCRATCH ? memoryFormat(name) : findFormat(name);
    if (!format) missingFormat("texture",name);
    if (!format || !least || size>LM_MAX_DIM) return nullptr;
    // A depth texture has one level and only the graphics card writes it.
    if (format->depth) return usage==D3DUSAGE_DEPTHSTENCIL && pool==D3DPOOL_DEFAULT && (count=count ? count : 1)==1 ? format : nullptr;
    const UINT full=allLevels(size);
    if (usage & D3DUSAGE_AUTOGENMIPMAP) {
        // The program sees one level. Formats that cannot be drawn into really have only one.
        if (count>1 || pool==D3DPOOL_SYSTEMMEM) return nullptr;
        count=1;
    }
    if (!count) count=full;
    const bool target=usage & D3DUSAGE_RENDERTARGET;
    if (count>full || !goodPool(pool,usage) || (target && (!format->target || pool!=D3DPOOL_DEFAULT)) ||
        (usage & ~DWORD((format->stored==GPU_A1 ? D3DUSAGE_TEXTAPI : 0)|D3DUSAGE_RENDERTARGET|D3DUSAGE_DYNAMIC|D3DUSAGE_AUTOGENMIPMAP))) return nullptr;
    return format;
}
static DWORD realUsage(const Format *format,DWORD usage) { return format->target ? usage : usage & ~D3DUSAGE_AUTOGENMIPMAP; }
HRESULT WINAPI Device::CreateTexture(UINT w,UINT h,UINT count,DWORD usage,D3DFORMAT name,D3DPOOL pool,IDirect3DTexture9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (extended && pool==D3DPOOL_MANAGED) return D3DERR_INVALIDCALL;
    auto format=textureFormat(std::max(w,h),std::min(w,h),count,usage,name,pool);
    if (!format || (gpu_blocks(format->gpu) && (w%4 || h%4))) return D3DERR_INVALIDCALL;
    const Shared like{0,uint32_t(name),usage,w,h,1,count,D3DRTYPE_TEXTURE,0,nullptr};
    Origin from;
    const HRESULT hr=origin(shared,pool,count==1 && true,like,from);
    if (FAILED(hr)) return hr;
    auto made=BORN(this,Texture,this,format,D3DSURFACE_DESC{name,D3DRTYPE_SURFACE,realUsage(format,usage),pool,D3DMULTISAMPLE_NONE,0,w,h},count,from);
    if (!made) return E_OUTOFMEMORY;
    share(shared,pool,like,made->id);
    if ((usage & D3DUSAGE_RENDERTARGET) && !from.id) for (auto s : made->surfaces) clear(s,s->bounds(),0);
    if (format->depth && !from.id) clearDepth(made->surfaces[0],made->surfaces[0]->bounds(),format->gpu==GPU_DEPTH_STENCIL ? 3 : 1,1,0);
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateCubeTexture(UINT size,UINT count,DWORD usage,D3DFORMAT name,D3DPOOL pool,IDirect3DCubeTexture9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (extended && pool==D3DPOOL_MANAGED) return D3DERR_INVALIDCALL;
    auto format=textureFormat(size,size,count,usage,name,pool);
    if (!format || (gpu_blocks(format->gpu) && size%4)) return D3DERR_INVALIDCALL;
    if (format->depth) return D3DERR_INVALIDCALL;
    const Shared like{0,uint32_t(name),usage,size,size,1,count,D3DRTYPE_CUBETEXTURE,0,nullptr};
    Origin from;
    const HRESULT hr=origin(shared,pool,count==1 && false,like,from);
    if (FAILED(hr)) return hr;
    auto made=BORN(this,CubeTexture,this,format,D3DSURFACE_DESC{name,D3DRTYPE_SURFACE,realUsage(format,usage),pool,D3DMULTISAMPLE_NONE,0,size,size},count,from);
    if (!made) return E_OUTOFMEMORY;
    share(shared,pool,like,made->id);
    if ((usage & D3DUSAGE_RENDERTARGET) && !from.id) for (auto s : made->surfaces) clear(s,s->bounds(),0);
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateVolumeTexture(UINT w,UINT h,UINT depth,UINT count,DWORD usage,D3DFORMAT name,D3DPOOL pool,IDirect3DVolumeTexture9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (extended && pool==D3DPOOL_MANAGED) return D3DERR_INVALIDCALL;
    auto format=textureFormat(std::max({w,h,depth}),std::min({w,h,depth}),count,usage,name,pool);
    if (!format || format->depth || depth>2048 || w>2048 || h>2048 || (usage & ~D3DUSAGE_DYNAMIC) || (gpu_blocks(format->gpu) && (w%4 || h%4))) return D3DERR_INVALIDCALL;
    const Shared like{0,uint32_t(name),usage,w,h,depth,count,D3DRTYPE_VOLUMETEXTURE,0,nullptr};
    Origin from;
    const HRESULT hr=origin(shared,pool,count==1 && false,like,from);
    if (FAILED(hr)) return hr;
    auto made=BORN(this,VolumeTexture,this,format,D3DSURFACE_DESC{name,D3DRTYPE_SURFACE,usage,pool,D3DMULTISAMPLE_NONE,0,w,h},depth,count,from);
    if (!made) return E_OUTOFMEMORY;
    share(shared,pool,like,made->id);
    made->AddRef();
    *out=made;
    return D3D_OK;
}
// The source may have larger levels that the target leaves out. Only what changed since the last update moves. Another
// target gets everything, and so does one whose source is memory of the program, which changes without a lock.
template<class T> static HRESULT updateSurfaces(T *a,T *b) {
    size_t skip=0;
    auto &first=b->surfaces[0]->desc;
    while (skip<a->levels && (a->surfaces[skip]->desc.Width!=first.Width || a->surfaces[skip]->desc.Height!=first.Height)) skip++;
    if (a->surfaces[0]->format!=b->surfaces[0]->format || a->levels<skip+b->levels) return D3DERR_INVALIDCALL;
    for (size_t face=0;face<T::faces;face++) for (size_t i=0;i<b->levels;i++) {
        auto s=a->surfaces[face*a->levels+skip+i], t=b->surfaces[face*b->levels+i];
        RECT r=s->part(a->surfaces[face*a->levels]->dirty,skip+i);
        UnionRect(&r,&r,&s->dirty);
        t->take(s,a->updated!=b->id || s->given ? s->bounds() : r);
    }
    for (auto s : a->surfaces) s->dirty={};
    a->updated=b->id;
    b->stale=b->automatic();
    return D3D_OK;
}
HRESULT WINAPI Device::UpdateTexture(IDirect3DBaseTexture9 *from,IDirect3DBaseTexture9 *to) {
    auto a=sampledOf(from), b=sampledOf(to);
    if (!a || !b || a->pool!=D3DPOOL_SYSTEMMEM || b->pool!=D3DPOOL_DEFAULT || from->GetType()!=to->GetType()) return D3DERR_INVALIDCALL;
    if (from->GetType()==D3DRTYPE_TEXTURE) return updateSurfaces(static_cast<Texture *>(from),static_cast<Texture *>(to));
    if (from->GetType()==D3DRTYPE_CUBETEXTURE) return updateSurfaces(static_cast<CubeTexture *>(from),static_cast<CubeTexture *>(to));
    auto v=static_cast<VolumeTexture *>(from), w=static_cast<VolumeTexture *>(to);
    if (v->levels!=w->levels || v->volumes[0]->memory.size()!=w->volumes[0]->memory.size() || v->volumes[0]->format!=w->volumes[0]->format)
        return D3DERR_INVALIDCALL;
    for (UINT i=0;i<w->levels;i++) {
        auto s=v->volumes[i], t=w->volumes[i];
        const D3DBOX b=v->updated!=w->id ? s->bounds() : Volume::both(s->part(v->volumes[0]->dirty,i),s->dirty);
        if (Volume::empty(b)) continue;
        t->memory=s->memory;
        t->send(b);
    }
    for (auto s : v->volumes) s->dirty={};
    v->updated=w->id;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateVertexBuffer(UINT size,DWORD usage,DWORD fvf,D3DPOOL pool,IDirect3DVertexBuffer9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (extended && pool==D3DPOOL_MANAGED) return D3DERR_INVALIDCALL;
    if (!size || size>LM_GPU_MAX_BATCH/2 || !goodPool(pool,usage) || pool==D3DPOOL_SCRATCH) return D3DERR_INVALIDCALL;
    const Shared like{0,fvf,usage,size,1,1,1,D3DRTYPE_VERTEXBUFFER,0,nullptr};
    Origin from;
    const HRESULT hr=shared && pool!=D3DPOOL_DEFAULT ? D3DERR_INVALIDCALL : origin(shared,pool,true,like,from);
    if (FAILED(hr)) return hr;
    auto made=BORN(this,VertexBuffer,this,D3DVERTEXBUFFER_DESC{D3DFMT_VERTEXDATA,D3DRTYPE_VERTEXBUFFER,usage,pool,size,fvf},from);
    if (!made) return E_OUTOFMEMORY;
    share(shared,pool,like,made->id,made->store);
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateIndexBuffer(UINT size,DWORD usage,D3DFORMAT format,D3DPOOL pool,IDirect3DIndexBuffer9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (extended && pool==D3DPOOL_MANAGED) return D3DERR_INVALIDCALL;
    if (!size || size>LM_GPU_MAX_BATCH/2 || !goodPool(pool,usage) || pool==D3DPOOL_SCRATCH ||
        (format!=D3DFMT_INDEX16 && format!=D3DFMT_INDEX32)) return D3DERR_INVALIDCALL;
    const Shared like{0,uint32_t(format),usage,size,1,1,1,D3DRTYPE_INDEXBUFFER,0,nullptr};
    Origin from;
    const HRESULT hr=shared && pool!=D3DPOOL_DEFAULT ? D3DERR_INVALIDCALL : origin(shared,pool,true,like,from);
    if (FAILED(hr)) return hr;
    auto made=BORN(this,IndexBuffer,this,D3DINDEXBUFFER_DESC{format,D3DRTYPE_INDEXBUFFER,usage,pool,size},from);
    if (!made) return E_OUTOFMEMORY;
    share(shared,pool,like,made->id,made->store);
    made->AddRef();
    *out=made;
    return D3D_OK;
}

HRESULT WINAPI Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9 *from,IDirect3DVertexDeclaration9 **out) {
    if (!from || !out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    std::vector<D3DVERTEXELEMENT9> list;
    for (;from->Stream!=0xff;from++) {
        if (from->Stream>=GPU_STREAMS || from->Type>=D3DDECLTYPE_UNUSED || list.size()==64) return D3DERR_INVALIDCALL;
        if (from->Offset%4) return E_FAIL;
        list.push_back(*from);
    }
    auto made=BORN(this,Declaration,this,std::move(list));
    if (!made) return E_OUTOFMEMORY;
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::SetVertexDeclaration(IDirect3DVertexDeclaration9 *next) {
    const DWORD none=0;
    if (record(Kept::Layout,0,0,&none,4,static_cast<Declaration *>(next))) return D3D_OK;
    Drawing::swap(drawing.declaration,static_cast<Declaration *>(next));
    drawing.fvf=0;
    return D3D_OK;
}
HRESULT WINAPI Device::GetVertexDeclaration(IDirect3DVertexDeclaration9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    if ((*out=drawing.declaration)) (*out)->AddRef();
    return D3D_OK;
}
HRESULT WINAPI Device::SetFVF(DWORD fvf) {
    if (!fvf) return D3D_OK;
    Declaration *made=nullptr;
    for (auto &k : drawing.known) if (k.first==fvf) made=k.second;
    if (!made) {
        made=BORN(this,Declaration,this,elementsOf(fvf));
        if (!made) return E_OUTOFMEMORY;
        made->use();
        drawing.known.push_back({fvf,made});
    }
    if (record(Kept::Layout,0,0,&fvf,4,made)) return D3D_OK;
    Drawing::swap(drawing.declaration,made);
    drawing.fvf=fvf;
    return D3D_OK;
}
HRESULT WINAPI Device::GetFVF(DWORD *out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=drawing.fvf;
    return D3D_OK;
}
HRESULT WINAPI Device::SetStreamSource(UINT index,IDirect3DVertexBuffer9 *buffer,UINT offset,UINT stride) {
    if (index>=GPU_STREAMS || offset%4) return D3DERR_INVALIDCALL;
    const UINT place[]={offset,stride};
    if (record(Kept::Stream,index,0,place,8,static_cast<VertexBuffer *>(buffer))) return D3D_OK;
    auto &s=drawing.streams[index];
    Drawing::swap(s.buffer,static_cast<VertexBuffer *>(buffer));
    // Without a buffer the old numbers stay.
    if (buffer) { s.offset=offset; s.stride=stride; }
    return D3D_OK;
}
HRESULT WINAPI Device::GetStreamSource(UINT index,IDirect3DVertexBuffer9 **out,UINT *offset,UINT *stride) {
    if (index>=GPU_STREAMS || !out) return D3DERR_INVALIDCALL;
    auto &s=drawing.streams[index];
    if ((*out=s.buffer)) (*out)->AddRef();
    if (offset) *offset=s.offset;
    if (stride) *stride=s.stride;
    return D3D_OK;
}
HRESULT WINAPI Device::SetStreamSourceFreq(UINT index,UINT value) {
    const bool copies=value & D3DSTREAMSOURCE_INSTANCEDATA, often=value & D3DSTREAMSOURCE_INDEXEDDATA;
    if (index>=GPU_STREAMS || !value || (copies && (!index || often))) return D3DERR_INVALIDCALL;
    const DWORD v=value;
    if (!record(Kept::Frequency,index,0,&v,4)) drawing.streams[index].frequency=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetStreamSourceFreq(UINT index,UINT *out) {
    if (index>=GPU_STREAMS || !out) return D3DERR_INVALIDCALL;
    *out=drawing.streams[index].frequency;
    return D3D_OK;
}
HRESULT WINAPI Device::SetIndices(IDirect3DIndexBuffer9 *buffer) {
    if (record(Kept::Indices,0,0,nullptr,0,static_cast<IndexBuffer *>(buffer))) return D3D_OK;
    Drawing::swap(drawing.indices,static_cast<IndexBuffer *>(buffer));
    return D3D_OK;
}
HRESULT WINAPI Device::GetIndices(IDirect3DIndexBuffer9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    if ((*out=drawing.indices)) (*out)->AddRef();
    return D3D_OK;
}

HRESULT WINAPI Device::SetTexture(DWORD stage,IDirect3DBaseTexture9 *texture) {
    if (stage==D3DDMAPSAMPLER) return D3D_OK; // For displacement, which no card had for long
    if ((stage=Drawing::samplerAt(stage))==GPU_ALL_SAMPLERS) return D3DERR_INVALIDCALL;
    auto t=sampledOf(texture);
    if (t && !t->id) return D3DERR_INVALIDCALL;
    if (record(Kept::Texture,stage,0,nullptr,0,t)) return D3D_OK;
    Drawing::swap(drawing.textures[stage],t);
    return D3D_OK;
}
HRESULT WINAPI Device::GetTexture(DWORD stage,IDirect3DBaseTexture9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if ((stage=Drawing::samplerAt(stage))==GPU_ALL_SAMPLERS) return D3D_OK;
    if (auto t=drawing.textures[stage]) (*out=t->com())->AddRef();
    return D3D_OK;
}
HRESULT WINAPI Device::SetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD value) {
    if (stage<GPU_STAGES && DWORD(type)<33 && !record(Kept::Stage,stage,type,&value,4)) drawing.stages[stage][type]=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD *out) {
    if (!out || stage>=GPU_STAGES || DWORD(type)>=33) return D3DERR_INVALIDCALL;
    *out=drawing.stages[stage][type];
    return D3D_OK;
}
HRESULT WINAPI Device::SetSamplerState(DWORD stage,D3DSAMPLERSTATETYPE type,DWORD value) {
    stage=Drawing::samplerAt(stage);
    if (stage<GPU_ALL_SAMPLERS && DWORD(type)<14 && !record(Kept::Sampler,stage,type,&value,4)) drawing.samplers[stage][type]=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetSamplerState(DWORD stage,D3DSAMPLERSTATETYPE type,DWORD *out) {
    stage=Drawing::samplerAt(stage);
    if (!out || stage>=GPU_ALL_SAMPLERS || DWORD(type)>=14) return D3DERR_INVALIDCALL;
    *out=drawing.samplers[stage][type];
    return D3D_OK;
}
HRESULT WINAPI Device::SetTransform(D3DTRANSFORMSTATETYPE type,const D3DMATRIX *m) {
    const int slot=Drawing::slotOf(type);
    if (!m) return D3DERR_INVALIDCALL;
    if (slot>=0 && !record(Kept::Transform,slot,0,m,sizeof *m)) {
        drawing.transforms[slot]=*m;
        drawing.changed(slot);
    }
    return D3D_OK;
}
HRESULT WINAPI Device::GetTransform(D3DTRANSFORMSTATETYPE type,D3DMATRIX *out) {
    const int slot=Drawing::slotOf(type);
    if (!out || slot<0) return D3DERR_INVALIDCALL;
    *out=drawing.transforms[slot];
    return D3D_OK;
}
HRESULT WINAPI Device::MultiplyTransform(D3DTRANSFORMSTATETYPE type,const D3DMATRIX *m) {
    const int slot=Drawing::slotOf(type);
    if (!m || slot<0) return D3DERR_INVALIDCALL;
    drawing.transforms[slot]=product(*m,drawing.transforms[slot]);
    drawing.changed(slot);
    return D3D_OK;
}
HRESULT WINAPI Device::SetMaterial(const D3DMATERIAL9 *m) {
    if (!m) return D3DERR_INVALIDCALL;
    static_assert(sizeof *m==68);
    // One word more than an item holds. The power is kept as its own item.
    if (record(Kept::Material,0,0,m,64)) { record(Kept::Material,1,0,&m->Power,4); return D3D_OK; }
    drawing.material=*m;
    return D3D_OK;
}
HRESULT WINAPI Device::GetMaterial(D3DMATERIAL9 *out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=drawing.material;
    return D3D_OK;
}
HRESULT WINAPI Device::SetLight(DWORD index,const D3DLIGHT9 *light) {
    if (!light || light->Type<D3DLIGHT_POINT || light->Type>D3DLIGHT_DIRECTIONAL) return D3DERR_INVALIDCALL;
    static_assert(sizeof *light==104);
    if (!record(Kept::Light,index&0xffff,index>>16,light,sizeof *light)) drawing.made(index).light=*light;
    return D3D_OK;
}
HRESULT WINAPI Device::GetLight(DWORD index,D3DLIGHT9 *out) {
    auto l=drawing.light(index);
    if (!out || !l) return D3DERR_INVALIDCALL;
    *out=l->light;
    return D3D_OK;
}
HRESULT WINAPI Device::LightEnable(DWORD index,WINBOOL on) {
    const DWORD value=on!=0;
    if (!record(Kept::LightOn,index&0xffff,index>>16,&value,4)) drawing.made(index).on=on!=0;
    return D3D_OK;
}
HRESULT WINAPI Device::GetLightEnable(DWORD index,WINBOOL *out) {
    auto l=drawing.light(index);
    if (!out || !l) return D3DERR_INVALIDCALL;
    *out=l->on ? 128 : 0; // Windows answers with this number
    return D3D_OK;
}
HRESULT WINAPI Device::SetClipPlane(DWORD index,const float *plane) {
    if (!plane || index>=6) return D3DERR_INVALIDCALL;
    if (!record(Kept::Plane,index,0,plane,16)) memcpy(drawing.planes[index],plane,16);
    return D3D_OK;
}
HRESULT WINAPI Device::GetClipPlane(DWORD index,float *out) {
    if (!out || index>=6) return D3DERR_INVALIDCALL;
    memcpy(out,drawing.planes[index],16);
    return D3D_OK;
}
HRESULT WINAPI Device::ValidateDevice(DWORD *passes) {
    if (!passes) return D3DERR_INVALIDCALL;
    *passes=1;
    return D3D_OK;
}

HRESULT WINAPI StateBlock::Capture() {
    auto &g=device->drawing;
    for (auto &i : items) {
        auto take=[&](const void *from,size_t size) { memcpy(i.words,from,size); };
        switch (i.kind) {
            case Kept::Render: take(&device->states[i.a],4); break;
            case Kept::Stage: take(&g.stages[i.a][i.b],4); break;
            case Kept::Sampler: take(&g.samplers[i.a][i.b],4); break;
            case Kept::Transform: take(&g.transforms[i.a],64); break;
            case Kept::Texture: hold(i,g.textures[i.a]); break;
            case Kept::Stream: take(&g.streams[i.a].offset,8); hold(i,g.streams[i.a].buffer); break;
            case Kept::Indices: hold(i,g.indices); break;
            case Kept::Layout: take(&g.fvf,4); hold(i,g.declaration); break;
            case Kept::Vertex: hold(i,g.vertex); break;
            case Kept::Pixel: hold(i,g.pixel); break;
            case Kept::Floats: take(g.constants[i.a].floats[i.b],16); break;
            case Kept::Integers: take(g.constants[i.a].integers[i.b],16); break;
            case Kept::Flags: i.words[0]=g.constants[i.a].flags[i.b/32]>>i.b%32&1; break;
            case Kept::Viewport: take(&device->viewport,sizeof device->viewport); break;
            case Kept::Scissor: take(&device->scissor,sizeof device->scissor); break;
            case Kept::Material: if (i.a) take(&g.material.Power,4); else take(&g.material,64); break;
            case Kept::Light: take(&g.made(i.a|DWORD(i.b)<<16).light,sizeof(D3DLIGHT9)); break;
            case Kept::LightOn: i.words[0]=g.made(i.a|DWORD(i.b)<<16).on; break;
            case Kept::Plane: take(g.planes[i.a],16); break;
            case Kept::Frequency: i.words[0]=g.streams[i.a].frequency; break;
        }
    }
    return D3D_OK;
}
HRESULT WINAPI StateBlock::Apply() {
    if (device->recording) return D3DERR_INVALIDCALL;
    auto &g=device->drawing;
    for (auto &i : items) {
        const DWORD *w=i.words;
        switch (i.kind) {
            case Kept::Render: device->states[i.a]=w[0]; break;
            case Kept::Stage: g.stages[i.a][i.b]=w[0]; break;
            case Kept::Sampler: g.samplers[i.a][i.b]=w[0]; break;
            case Kept::Transform: memcpy(&g.transforms[i.a],w,64); g.changed(i.a); break;
            case Kept::Texture: Drawing::swap(g.textures[i.a],static_cast<Sampled *>(i.object)); break;
            case Kept::Stream: device->SetStreamSource(i.a,static_cast<VertexBuffer *>(i.object),w[0],w[1]); break;
            case Kept::Indices: Drawing::swap(g.indices,static_cast<IndexBuffer *>(i.object)); break;
            case Kept::Layout: Drawing::swap(g.declaration,static_cast<Declaration *>(i.object)); g.fvf=w[0]; break;
            case Kept::Vertex: Drawing::swap(g.vertex,static_cast<VertexShader *>(i.object)); break;
            case Kept::Pixel: Drawing::swap(g.pixel,static_cast<PixelShader *>(i.object)); break;
            case Kept::Floats: device->setFloats(i.a,i.b,reinterpret_cast<const float *>(w),1); break;
            case Kept::Integers: device->setIntegers(i.a,i.b,reinterpret_cast<const int *>(w),1); break;
            case Kept::Flags: device->setFlags(i.a,i.b,reinterpret_cast<const WINBOOL *>(w),1); break;
            case Kept::Viewport: memcpy(&device->viewport,w,sizeof device->viewport); break;
            case Kept::Scissor: memcpy(&device->scissor,w,sizeof device->scissor); break;
            case Kept::Material: if (i.a) memcpy(&g.material.Power,w,4); else memcpy(&g.material,w,64); break;
            case Kept::Light: memcpy(&g.made(i.a|DWORD(i.b)<<16).light,w,sizeof(D3DLIGHT9)); break;
            case Kept::LightOn: g.made(i.a|DWORD(i.b)<<16).on=w[0]; break;
            case Kept::Plane: memcpy(g.planes[i.a],w,16); break;
            case Kept::Frequency: g.streams[i.a].frequency=w[0]; break;
        }
    }
    return D3D_OK;
}
HRESULT WINAPI Device::CreateStateBlock(D3DSTATEBLOCKTYPE type,IDirect3DStateBlock9 **out) {
    if (!out || type<D3DSBT_ALL || type>D3DSBT_VERTEXSTATE || recording) return D3DERR_INVALIDCALL;
    *out=nullptr;
    auto made=BORN(this,StateBlock,this);
    if (!made) return E_OUTOFMEMORY;
    made->list(type,drawing);
    if (type==D3DSBT_ALL) made->items.push_back({Kept::Material,1,0,{},nullptr});
    made->Capture();
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::BeginStateBlock() {
    if (recording) return D3DERR_INVALIDCALL;
    recording=BORN(this,StateBlock,this);
    if (!recording) return E_OUTOFMEMORY;
    recording->use();
    return D3D_OK;
}
HRESULT WINAPI Device::EndStateBlock(IDirect3DStateBlock9 **out) {
    if (!out || !recording) return D3DERR_INVALIDCALL;
    auto made=recording;
    recording=nullptr;
    made->AddRef();
    made->unuse();
    *out=made;
    return D3D_OK;
}
Query::~Query() { if (id) device->host.destroy(id); }
HRESULT WINAPI Query::Issue(DWORD flags) {
    const bool pair=type==D3DQUERYTYPE_OCCLUSION || type==D3DQUERYTYPE_TIMESTAMPDISJOINT; // Others only have an end
    if (flags!=D3DISSUE_END && !(pair && flags==D3DISSUE_BEGIN)) return D3DERR_INVALIDCALL;
    // Events and time stamps have no beginning. Both are there once the card has got so far.
    const bool begin=flags==D3DISSUE_BEGIN, event=type==D3DQUERYTYPE_EVENT, time=type==D3DQUERYTYPE_TIMESTAMP || event;
    if (!time && type!=D3DQUERYTYPE_OCCLUSION) { open=begin; return D3D_OK; }
    if (!begin && !open && !time) { value=0; waiting=false; return D3D_OK; }
    if (!id) id=Host::newId();
    auto c=device->host.add<GpuCount>(GPU_COUNT);
    c->id=id;
    c->what=event ? GPU_COUNT_EVENT : time ? GPU_COUNT_TIME : begin ? GPU_COUNT_BEGIN : GPU_COUNT_END;
    open=begin;
    waiting=!begin;
    batch=device->host.batches;
    return D3D_OK;
}
HRESULT WINAPI Query::GetData(void *out,DWORD size,DWORD flags) {
    if ((size && !out) || (flags & ~D3DGETDATA_FLUSH)) return D3DERR_INVALIDCALL;
    uint64_t done=type==D3DQUERYTYPE_TIMESTAMPFREQ ? 1000000000 : type==D3DQUERYTYPE_EVENT; // The clock never breaks, so disjoint is false
    if (open) return D3DERR_INVALIDCALL;
    if (type==D3DQUERYTYPE_OCCLUSION || type==D3DQUERYTYPE_TIMESTAMP || type==D3DQUERYTYPE_EVENT) {
        // Without a flush flag the work is sent too. Otherwise a program that only asks again waits forever.
        if (waiting) {
            uint64_t n;
            if (!device->host.counted(id,batch,n)) return device->host.failed ? D3DERR_DEVICELOST : S_FALSE;
            value=n;
            waiting=false;
        } else if (flags & D3DGETDATA_FLUSH) device->host.flush(); // Asked for, also when nothing was issued
        if (type!=D3DQUERYTYPE_EVENT) done=value;
    } else if (flags & D3DGETDATA_FLUSH) device->host.flush();
    if (out) memcpy(out,&done,std::min<DWORD>(size,GetDataSize()));
    return S_OK;
}
HRESULT WINAPI Device::CreateQuery(D3DQUERYTYPE type,IDirect3DQuery9 **out) {
    if (out) *out=nullptr;
    if (type!=D3DQUERYTYPE_EVENT && type!=D3DQUERYTYPE_OCCLUSION && !(type>=D3DQUERYTYPE_TIMESTAMP && type<=D3DQUERYTYPE_TIMESTAMPFREQ)) {
        if (host.trace) std::fprintf(stderr,"trace query of type %d refused\n",int(type));
        return D3DERR_NOTAVAILABLE;
    }
    if (!out) return D3D_OK; // Only asking
    if (host.trace) std::fprintf(stderr,"trace query of type %d made\n",int(type));
    auto made=BORN(this,Query,this,type);
    if (!made) return E_OUTOFMEMORY;
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::SetCursorProperties(UINT x,UINT y,IDirect3DSurface9 *surface) {
    auto s=static_cast<Surface *>(surface);
    if (!s || s->desc.Format!=D3DFMT_A8R8G8B8 || x>=s->desc.Width || y>=s->desc.Height) return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT l;
    HRESULT hr=s->LockRect(&l,nullptr,D3DLOCK_READONLY);
    if (FAILED(hr)) return hr;
    const LONG w=s->desc.Width, h=s->desc.Height;
    BITMAPV5HEADER info{};
    info.bV5Size=sizeof info;
    info.bV5Width=w;
    info.bV5Height=-h;
    info.bV5Planes=1;
    info.bV5BitCount=32;
    info.bV5Compression=BI_BITFIELDS;
    info.bV5RedMask=0xff0000; info.bV5GreenMask=0xff00; info.bV5BlueMask=0xff; info.bV5AlphaMask=0xff000000;
    void *pixels=nullptr;
    HDC dc=GetDC(nullptr);
    HBITMAP color=CreateDIBSection(dc,reinterpret_cast<BITMAPINFO *>(&info),DIB_RGB_COLORS,&pixels,nullptr,0);
    ReleaseDC(nullptr,dc);
    HBITMAP mask=CreateBitmap(w,h,1,1,nullptr);
    if (pixels) for (LONG row=0;row<h;row++) memcpy(static_cast<BYTE *>(pixels)+row*w*4,static_cast<BYTE *>(l.pBits)+row*l.Pitch,w*4);
    s->UnlockRect();
    ICONINFO icon{FALSE,x,y,mask,color};
    HCURSOR made=color && mask ? CreateIconIndirect(&icon) : nullptr;
    if (color) DeleteObject(color);
    if (mask) DeleteObject(mask);
    if (!made) return D3DERR_INVALIDCALL;
    if (cursorShown) SetCursor(made);
    if (cursor) DestroyCursor(cursor);
    cursor=made;
    return D3D_OK;
}
BOOL WINAPI Device::ShowCursor(BOOL show) {
    const BOOL before=cursorShown;
    if (cursor) {
        cursorShown=show!=0;
        SetCursor(show ? cursor : nullptr);
    }
    return before;
}

// The color parts of the pipeline, in the numbers that the Metal side takes.
static uint32_t pack(DWORD op,DWORD a,DWORD b,DWORD c) { return (op&255)|(a&63)<<8|(b&63)<<16|(c&63)<<24; }
// How many of the three arguments an operation reads, as bits for 1, 2 and 0.
static int reads(DWORD op) {
    return op==D3DTOP_SELECTARG1 ? 1 : op==D3DTOP_SELECTARG2 ? 2 : op==D3DTOP_MULTIPLYADD || op==D3DTOP_LERP ? 7 : 3;
}
static bool wantsTexture(DWORD op,DWORD a,DWORD b,DWORD c) {
    const int used=reads(op);
    auto is=[](DWORD arg) { return (arg & D3DTA_SELECTMASK)==D3DTA_TEXTURE; };
    return op>D3DTOP_DISABLE && ((used&1 && is(a)) || (used&2 && is(b)) || (used&4 && is(c)) ||
                                 op==D3DTOP_BLENDTEXTUREALPHA || op==D3DTOP_BLENDTEXTUREALPHAPM);
}
// Blended vertices are already in the world when the usual code gets them.
D3DMATRIX Device::world(const GpuDraw &d) const {
    const uint32_t blend=d.fixed.flags>>GPU_BLEND&7;
    if (!blend || blend==GPU_TWEEN) return drawing.transforms[Drawing::WORLD];
    D3DMATRIX same{};
    for (int i=0;i<4;i++) same.m[i][i]=1;
    return same;
}
// Without a picture only the vertex side counts, and it does not matter whether the place is visible.
bool Device::fill(GpuDraw &d,const Inline &given,bool shown) {
    for (auto &e : drawing.declaration->elements) {
        if (e.Usage==D3DDECLUSAGE_POSITIONT) d.fixed.flags|=GPU_PRETRANSFORMED;
        auto &s=drawing.streams[e.Stream];
        if (given.vertices ? e.Stream!=0 : !s.buffer) continue;
        if (d.elementCount==GPU_ELEMENTS) { missing("more than 16 vertex elements"); break; }
        d.streams[e.Stream]=given.vertices ? GpuStream{0,0,given.stride,0} : GpuStream{s.buffer->id,s.offset,s.stride,d.indexBytes && (s.frequency & D3DSTREAMSOURCE_INSTANCEDATA) ? std::max<UINT>(s.frequency & 0x3fffffff,1) : 0};
        d.elements[d.elementCount++]={e.Stream,e.Offset,e.Type,uint32_t(e.Usage)|uint32_t(e.UsageIndex)<<8};
    }
    if (!d.elementCount) return false;
    const bool screen=d.fixed.flags & GPU_PRETRANSFORMED;
    // Vertices in screen coordinates skip the vertex shader.
    if (drawing.vertex && !screen) d.vertexShader=drawing.vertex->id;
    if (drawing.pixel) d.pixelShader=drawing.pixel->id;

    // Position
    if (const DWORD blend=states[D3DRS_VERTEXBLEND]; blend && !screen && !d.vertexShader) {
        const bool indexed=states[D3DRS_INDEXEDVERTEXBLENDENABLE];
        if (blend==D3DVBF_TWEENING) d.fixed.flags|=GPU_LIGHTING_USED|uint32_t(GPU_TWEEN)<<GPU_BLEND;
        else if (blend<=D3DVBF_3WEIGHTS || (blend==D3DVBF_0WEIGHTS && indexed))
            d.fixed.flags|=uint32_t(blend==D3DVBF_0WEIGHTS ? 1 : blend+1)<<GPU_BLEND|(indexed ? GPU_BLEND_INDEXED : 0);
    }
    auto &c=d.uniforms;
    auto &v=viewport;
    const D3DMATRIX all=product(product(world(d),drawing.transforms[0]),drawing.transforms[1]);
    memcpy(c.transform,&all,sizeof c.transform);
    c.origin[0]=v.X; c.origin[1]=v.Y;
    c.size[0]=v.Width; c.size[1]=v.Height;
    c.half[0]=63.f/64/(v.Width*stretch[0]); c.half[1]=-63.f/64/(v.Height*stretch[1]);
    const float view[]={v.X*stretch[0],v.Y*stretch[1],v.Width*stretch[0],v.Height*stretch[1],screen ? 0 : v.MinZ,screen ? 1 : v.MaxZ};
    memcpy(d.viewport,view,sizeof view);
    RECT area={LONG(view[0]+0.5f),LONG(view[1]+0.5f),LONG(view[0]+view[2]+0.5f),LONG(view[1]+view[3]+0.5f)}, whole=target->bounds();
    for (auto o : {others[0],others[1],others[2],depth}) {
        RECT size;
        if (shown && o && !IntersectRect(&whole,&whole,&(size=o->bounds()))) return false;
    }
    if (shown && (!IntersectRect(&area,&area,&whole) || (states[D3DRS_SCISSORTESTENABLE] && !IntersectRect(&area,&area,&scissor)))) return false;
    d.scissor=boxOf(area);
    memcpy(&c.pointSize,&states[D3DRS_POINTSIZE],4);

    // Texture stages
    colorOf(states[D3DRS_TEXTUREFACTOR],c.factor);
    auto sampler=[&](DWORD i) {
        auto t=drawing.textures[i];
        if (t) t->seen=true;
        if (t && t->stale) {
            host.add<GpuMips>(GPU_MIPS)->id=t->id;
            t->stale=false;
        }
        if (t && t->palette) dye(t);
        const auto &p=drawing.samplers[i];
        const DWORD border=p[D3DSAMP_BORDERCOLOR];
        auto filter=[](DWORD f) { return f>D3DTEXF_ANISOTROPIC ? DWORD(D3DTEXF_LINEAR) : f; };
        d.textures[i]={t ? t->id : 0,gpu_sampler(p[D3DSAMP_ADDRESSU]&7,p[D3DSAMP_ADDRESSV]&7,p[D3DSAMP_ADDRESSW]&7,filter(p[D3DSAMP_MAGFILTER]),
            filter(p[D3DSAMP_MINFILTER]),std::min<DWORD>(filter(p[D3DSAMP_MIPFILTER]),2),
            std::min<DWORD>(std::max(p[D3DSAMP_MAXMIPLEVEL],t ? t->lod : 0),15),std::min<DWORD>(p[D3DSAMP_MAXANISOTROPY],16),
            border==0xffffffff ? 2 : border==0xff000000 ? 1 : 0,p[D3DSAMP_SRGBTEXTURE]!=0)};
        if (border && border!=0xff000000 && border!=0xffffffff &&
            (p[D3DSAMP_ADDRESSU]==D3DTADDRESS_BORDER || p[D3DSAMP_ADDRESSV]==D3DTADDRESS_BORDER || p[D3DSAMP_ADDRESSW]==D3DTADDRESS_BORDER)) {
            d.fixed.borders|=1u<<i;
            d.fixed.flags|=GPU_LIGHTING_USED;
        }
        if (i<GPU_SAMPLERS) memcpy(&c.bias[i],&p[D3DSAMP_MIPMAPLODBIAS],4);
    };
    for (DWORD i=0;i<GPU_STAGES;i++) {
        const auto &s=drawing.stages[i];
        // The fixed vertex stage picks the coordinates, also for a pixel shader.
        const DWORD change=s[D3DTSS_TEXTURETRANSFORMFLAGS], count=std::min<DWORD>(change&7,4);
        if (!d.vertexShader) {
            d.fixed.coord[i]=s[D3DTSS_TEXCOORDINDEX]&7;
            const DWORD source=s[D3DTSS_TEXCOORDINDEX]>>16&7;
            if (!screen) d.fixed.coord[i]|=source<<GPU_COORD_SOURCE|count<<GPU_COORD_COUNT;
            if (!screen && (source || count)) d.fixed.flags|=GPU_LIGHTING_USED;
        }
        if ((change & D3DTTFF_PROJECTED) && drawing.pixel && drawing.pixel->program.major==1 && drawing.pixel->program.minor<4 &&
            drawing.pixel->program.samplers.count(i)) d.fixed.coord[i]=(d.fixed.coord[i] & ~(7u<<GPU_COORD_COUNT))|GPU_COORD_DIVIDE|count<<GPU_COORD_COUNT;
        const DWORD bump[]={D3DTSS_BUMPENVMAT00,D3DTSS_BUMPENVMAT01,D3DTSS_BUMPENVMAT10,D3DTSS_BUMPENVMAT11};
        for (int n=0;n<4;n++) memcpy(&c.bump[i][n],&s[bump[n]],4);
        memcpy(&c.light[i][0],&s[D3DTSS_BUMPENVLSCALE],4);
        memcpy(&c.light[i][1],&s[D3DTSS_BUMPENVLOFFSET],4);
    }
    if ((stipple || stippledAlpha) && d.primitive>=D3DPT_TRIANGLELIST) {
        d.fixed.borders|=(stipple ? GPU_STIPPLE : 0)|(stippledAlpha ? GPU_STIPPLE_ALPHA : 0);
        if (stipple) d.fixed.flags|=GPU_LIGHTING_USED;
    }
    if (d.vertexShader) for (auto &x : drawing.vertex->program.samplers) if (x.first<4) sampler(GPU_SAMPLERS+x.first);
    if (drawing.pixel) for (auto &x : drawing.pixel->program.samplers) sampler(x.first);
    else for (DWORD i=0;i<GPU_STAGES;i++) {
        const auto &s=drawing.stages[i];
        DWORD op=s[D3DTSS_COLOROP], alpha=s[D3DTSS_ALPHAOP];
        if (op<=D3DTOP_DISABLE) break;
        auto t=drawing.textures[i];
        d.fixed.color[i]=pack(op,s[D3DTSS_COLORARG1],s[D3DTSS_COLORARG2],s[D3DTSS_COLORARG0]);
        d.fixed.alpha[i]=pack(alpha,s[D3DTSS_ALPHAARG1],s[D3DTSS_ALPHAARG2],s[D3DTSS_ALPHAARG0]);
        const bool colorTexture=wantsTexture(op,s[D3DTSS_COLORARG1],s[D3DTSS_COLORARG2],s[D3DTSS_COLORARG0]);
        const bool alphaTexture=wantsTexture(alpha,s[D3DTSS_ALPHAARG1],s[D3DTSS_ALPHAARG2],s[D3DTSS_ALPHAARG0]);
        // An operation on a texture that is not there passes the color through.
        if (!t && colorTexture) d.fixed.color[i]=pack(D3DTOP_SELECTARG1,D3DTA_CURRENT,0,0);
        if (!t && alphaTexture) d.fixed.alpha[i]=pack(D3DTOP_SELECTARG1,D3DTA_CURRENT,0,0);
        if (s[D3DTSS_RESULTARG]==D3DTA_TEMP) d.fixed.coord[i]|=512;
        colorOf(s[D3DTSS_CONSTANT],c.constant[i]);
        if (!t || !(colorTexture || alphaTexture)) continue;
        if (s[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED)
            d.fixed.coord[i]=(d.fixed.coord[i] & ~(7u<<GPU_COORD_COUNT))|GPU_COORD_DIVIDE|std::min<DWORD>(s[D3DTSS_TEXTURETRANSFORMFLAGS]&7,4)<<GPU_COORD_COUNT;
        d.fixed.coord[i]|=256|(keyedStages>>i&1 ? GPU_COORD_KEYED : 0);
        sampler(i);
    }

    // Output
    if (states[D3DRS_SHADEMODE]==D3DSHADE_FLAT) d.fixed.flags|=GPU_FLAT;
    if (states[D3DRS_SPECULARENABLE] && !drawing.pixel) d.fixed.flags|=GPU_ADD_SPECULAR;
    if (states[D3DRS_ALPHATESTENABLE] && states[D3DRS_ALPHAFUNC]<D3DCMP_ALWAYS) {
        d.fixed.alphaTest=states[D3DRS_ALPHAFUNC];
        c.alphaRef=states[D3DRS_ALPHAREF]&255;
    }
    const UINT samples=samplesOf(target->desc.MultiSampleType);
    if (samples>1 && (states[D3DRS_MULTISAMPLEMASK] & ((1u<<samples)-1))!=(1u<<samples)-1) {
        d.fixed.masked=1;
        memcpy(&c.depthBias[1],&states[D3DRS_MULTISAMPLEMASK],4);
    }
    d.cull=states[D3DRS_CULLMODE];
    d.fill=states[D3DRS_FILLMODE];
    const DWORD masks[]={D3DRS_COLORWRITEENABLE,D3DRS_COLORWRITEENABLE1,D3DRS_COLORWRITEENABLE2,D3DRS_COLORWRITEENABLE3};
    for (int i=0;i<4;i++) d.masks[i]=states[masks[i]]&15;
    d.srgb=states[D3DRS_SRGBWRITEENABLE]!=0;
    if (depth) {
        auto &z=d.depthState;
        z.test=states[D3DRS_ZENABLE]!=D3DZB_FALSE;
        z.write=states[D3DRS_ZWRITEENABLE]!=0;
        z.compare=states[D3DRS_ZFUNC];
        z.stencil=states[D3DRS_STENCILENABLE]!=0;
        const DWORD one[]={D3DRS_STENCILFUNC,D3DRS_STENCILFAIL,D3DRS_STENCILZFAIL,D3DRS_STENCILPASS};
        const DWORD two[]={D3DRS_CCW_STENCILFUNC,D3DRS_CCW_STENCILFAIL,D3DRS_CCW_STENCILZFAIL,D3DRS_CCW_STENCILPASS};
        for (int i=0;i<4;i++) {
            z.front[i]=states[one[i]];
            z.back[i]=states[states[D3DRS_TWOSIDEDSTENCILMODE] ? two[i] : one[i]];
        }
        z.readMask=states[D3DRS_STENCILMASK]&255;
        z.writeMask=states[D3DRS_STENCILWRITEMASK]&255;
        z.reference=states[D3DRS_STENCILREF]&255;
        memcpy(&z.slope,&states[D3DRS_SLOPESCALEDEPTHBIAS],4);
        memcpy(&c.depthBias[0],&states[D3DRS_DEPTHBIAS],4);
    }
    // Model 3 pixel shaders make their own fog.
    if (states[D3DRS_FOGENABLE] && !(drawing.pixel && drawing.pixel->program.major==3)) {
        const DWORD table=states[D3DRS_FOGTABLEMODE]&3, vertex=states[D3DRS_FOGVERTEXMODE]&3;
        auto &p=drawing.transforms[1];
        // A perspective projection fogs by the distance, others by depth.
        const bool distance=!screen && (p.m[0][3] || p.m[1][3] || p.m[2][3] || p.m[3][3]!=1);
        d.fixed.flags|=GPU_FOG|table<<GPU_FOG_TABLE|(table ? 0 : vertex<<GPU_FOG_VERTEX)|(table && distance ? GPU_FOG_W : 0);
        colorOf(states[D3DRS_FOGCOLOR],c.fogColor);
        memcpy(&c.fog[0],&states[D3DRS_FOGSTART],4);
        memcpy(&c.fog[1],&states[D3DRS_FOGEND],4);
        memcpy(&c.fog[2],&states[D3DRS_FOGDENSITY],4);
        const D3DMATRIX eye=product(world(d),drawing.transforms[0]);
        for (int i=0;i<4;i++) c.eyeDepth[i]=eye.m[i][2];
        if (states[D3DRS_RANGEFOGENABLE] && vertex && !table && !screen) d.fixed.flags|=GPU_RANGE_FOG|GPU_LIGHTING_USED;
    }
    colorOf(states[D3DRS_BLENDFACTOR],d.blendFactor);
    if ((d.blend[0]=states[D3DRS_ALPHABLENDENABLE]!=0)) {
        const bool apart=states[D3DRS_SEPARATEALPHABLENDENABLE];
        const DWORD order[]={D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_SRCBLENDALPHA,D3DRS_DESTBLENDALPHA,D3DRS_BLENDOPALPHA};
        for (int i=0;i<6;i++) d.blend[i+1]=states[order[apart ? i : i%3]];
        for (int i=0;i<6;i+=3) {
            auto &from=d.blend[i+1], &to=d.blend[i+2];
            // Two old source factors decide both sides.
            if (from==D3DBLEND_BOTHSRCALPHA) { from=D3DBLEND_SRCALPHA; to=D3DBLEND_INVSRCALPHA; }
            if (from==D3DBLEND_BOTHINVSRCALPHA) { from=D3DBLEND_INVSRCALPHA; to=D3DBLEND_SRCALPHA; }
            // A target without alpha counts as opaque, whatever its unused bits hold.
            if (target->format->opaque) for (auto f : {&from,&to}) {
                if (*f==D3DBLEND_DESTALPHA) *f=D3DBLEND_ONE;
                if (*f==D3DBLEND_INVDESTALPHA) *f=D3DBLEND_ZERO;
            }
        }
    }
    if (d.primitive==D3DPT_POINTLIST) {
        d.fixed.flags|=GPU_LIGHTING_USED;
        if (states[D3DRS_POINTSPRITEENABLE] && states[D3DRS_FILLMODE]!=D3DFILL_POINT) d.fixed.flags|=GPU_POINT_SPRITE;
        if (states[D3DRS_POINTSCALEENABLE] && !screen && !d.vertexShader) d.fixed.flags|=GPU_POINT_SCALE;
    }
    if (states[D3DRS_CLIPPLANEENABLE]&63 && !screen) {
        DWORD n=0;
        for (int i=0;i<6;i++) n+=states[D3DRS_CLIPPLANEENABLE]>>i&1;
        d.fixed.flags|=GPU_LIGHTING_USED|n<<GPU_PLANES;
    }
    if (states[D3DRS_LIGHTING] && !screen && !d.vertexShader) {
        d.fixed.flags|=GPU_LIT|GPU_LIGHTING_USED;
        if (states[D3DRS_SPECULARENABLE]) d.fixed.flags|=GPU_LIT_SPECULAR;
        if (states[D3DRS_LOCALVIEWER]) d.fixed.flags|=GPU_LOCAL_VIEWER;
        const DWORD sources[]={D3DRS_DIFFUSEMATERIALSOURCE,D3DRS_AMBIENTMATERIALSOURCE,D3DRS_SPECULARMATERIALSOURCE,D3DRS_EMISSIVEMATERIALSOURCE};
        if (states[D3DRS_COLORVERTEX]) for (int i=0;i<4;i++) d.fixed.flags|=std::min<DWORD>(states[sources[i]],2)<<(GPU_SOURCES+i*2);
    }
    if ((d.fixed.flags & GPU_LIGHTING_USED) && states[D3DRS_NORMALIZENORMALS] && !screen && !d.vertexShader) d.fixed.flags|=GPU_NORMALIZE;
    return true;
}
// Lights and matrices for the draws that need them. They are sent when they changed.
void Device::sendLighting(const GpuDraw &d) {
    static GpuLighting sent;
    GpuLighting l{};
    const D3DMATRIX view=product(world(d),drawing.transforms[0]);
    const bool fixed=!d.vertexShader && !(d.fixed.flags & GPU_PRETRANSFORMED);
    memcpy(l.view,&view,64);
    memcpy(&l.tween,&states[D3DRS_TWEENFACTOR],4);
    if (fixed) {
        D3DMATRIX turned, small=view;
        for (int i=0;i<3;i++) small.m[i][3]=small.m[3][i]=0;
        small.m[3][3]=1;
        if (inverse(small,turned)) for (int i=0;i<3;i++) for (int j=0;j<3;j++) l.normal[i][j]=turned.m[i][j];
        memcpy(l.textures,&drawing.transforms[2],sizeof l.textures);
    }
    if (d.fixed.flags & GPU_LIT) {
        colorOf(states[D3DRS_AMBIENT],l.ambient);
        auto &m=drawing.material;
        memcpy(l.materialDiffuse,&m.Diffuse,16); memcpy(l.materialAmbient,&m.Ambient,16);
        memcpy(l.materialSpecular,&m.Specular,16); memcpy(l.materialEmissive,&m.Emissive,16);
        l.power=m.Power;
        const D3DMATRIX &v=drawing.transforms[0];
        for (auto &from : drawing.lights) {
            if (!from.on || l.lights==8) continue;
            const D3DLIGHT9 &a=from.light;
            GpuLight &to=l.light[int(l.lights++)];
            memcpy(to.diffuse,&a.Diffuse,16); memcpy(to.specular,&a.Specular,16); memcpy(to.ambient,&a.Ambient,16);
            for (int i=0;i<3;i++) {
                to.position[i]=a.Position.x*v.m[0][i]+a.Position.y*v.m[1][i]+a.Position.z*v.m[2][i]+v.m[3][i];
                to.direction[i]=a.Direction.x*v.m[0][i]+a.Direction.y*v.m[1][i]+a.Direction.z*v.m[2][i];
            }
            const float n=sqrtf(to.direction[0]*to.direction[0]+to.direction[1]*to.direction[1]+to.direction[2]*to.direction[2]);
            if (n>0) for (int i=0;i<3;i++) to.direction[i]/=n;
            to.position[3]=a.Range; to.direction[3]=a.Falloff;
            to.fade[0]=a.Attenuation0; to.fade[1]=a.Attenuation1; to.fade[2]=a.Attenuation2; to.fade[3]=float(a.Type);
            to.cone[0]=cosf(a.Theta/2); to.cone[1]=cosf(a.Phi/2); to.cone[2]=oldLights;
        }
    }
    if (d.primitive==D3DPT_POINTLIST) {
        const DWORD sizes[]={D3DRS_POINTSIZE_MIN,D3DRS_POINTSIZE_MAX}, scales[]={D3DRS_POINTSCALE_A,D3DRS_POINTSCALE_B,D3DRS_POINTSCALE_C};
        for (int i=0;i<2;i++) memcpy(&l.points[i],&states[sizes[i]],4);
        for (int i=0;i<3;i++) memcpy(&l.pointScale[i],&states[scales[i]],4);
        l.points[1]=std::min(std::max(l.points[1],1.f),64.f); // The largest that is reported
        l.points[0]=std::min(std::max(l.points[0],1.f),l.points[1]);
        l.points[2]=float(viewport.Height);
    }
    // Planes are given in world space, or in clip space for a vertex shader.
    D3DMATRIX back;
    bool known=true;
    if (fixed && d.fixed.flags>>GPU_PLANES&7) known=inverse(product(drawing.transforms[0],drawing.transforms[1]),back);
    for (int i=0,n=0;i<6;i++) if (states[D3DRS_CLIPPLANEENABLE]>>i&1) {
        auto &p=drawing.planes[i];
        for (int j=0;j<4;j++) l.planes[n][j]=!fixed ? p[j] : !known ? 0 : back.m[j][0]*p[0]+back.m[j][1]*p[1]+back.m[j][2]*p[2]+back.m[j][3]*p[3];
        n++;
    }
    for (DWORD i=0;i<GPU_ALL_SAMPLERS;i++) if (d.fixed.borders>>i&1) colorOf(drawing.samplers[i][D3DSAMP_BORDERCOLOR],l.borders[i]);
    if (d.fixed.borders & GPU_STIPPLE) memcpy(l.stipple,stipple,sizeof l.stipple);
    l.head={GPU_LIGHTING,sizeof l};
    if (lightingSent && !memcmp(&l,&sent,sizeof l)) return;
    lightingSent=true;
    sent=l;
    *host.add<GpuLighting>(GPU_LIGHTING)=l;
}
// With LEGACYMETAL_TRACE=1 every new kind of draw is written to the log once.
void Device::traceDraw(const GpuDraw &d,bool visible) {
    static std::vector<std::string> seen;
    static const DWORD began=GetTickCount();
    char line[700];
    int n=std::snprintf(line,sizeof line,"kind=%u indexed=%u inline=%u vs=%u ps=%u target=%ux%u/%d depth=%d z=%u%u%u stencil=%u blend=%u:%u,%u,%u,%u,%u,%u mask=%x "
        "cull=%u alpha=%u/%.0f fog=%x bias=%g,%g fvf=%lx visible=%d textures",d.primitive,d.indexBytes,d.vertexBytes!=0,d.vertexShader,d.pixelShader,
        target->desc.Width,target->desc.Height,int(target->desc.Format),depth!=nullptr,d.depthState.test,d.depthState.write,d.depthState.compare,d.depthState.stencil,
        d.blend[0],d.blend[1],d.blend[2],d.blend[3],d.blend[4],d.blend[5],d.blend[6],d.masks[0],d.cull,d.fixed.alphaTest,d.uniforms.alphaRef,d.fixed.flags,
        d.uniforms.depthBias[0],d.depthState.slope,drawing.fvf,visible);
    for (int i=0;i<GPU_ALL_SAMPLERS;i++) if (d.textures[i].id) n+=std::snprintf(line+n,sizeof line-n," %d:%d",i,int(drawing.textures[i]->com()->GetType()));
    if (std::find(seen.begin(),seen.end(),line)!=seen.end()) return;
    seen.push_back(line);
    std::fprintf(stderr,"trace %.2f count=%u first=%u base=%d viewport=%.0f,%.0f,%.0fx%.0f,%g-%g %s\n",(GetTickCount()-began)/1000.,d.count,d.first,d.base,
                 d.viewport[0],d.viewport[1],d.viewport[2],d.viewport[3],d.viewport[4],d.viewport[5],line);
}
void Device::sendState(const GpuDraw &d) {
    // The Metal side has one set of shader constants, whoever wrote them last.
    static Device *latest;
    if (latest!=this) {
        for (auto &c : drawing.constants) c.all();
        drawing.worldFrom=0;
        drawing.worldTo=GPU_WORLD_COUNT;
    }
    latest=this;
    const uint32_t blend=d.fixed.flags>>GPU_BLEND&7;
    if (blend && blend!=GPU_TWEEN && drawing.worldFrom<drawing.worldTo) {
        const uint32_t n=drawing.worldTo-drawing.worldFrom;
        auto w=host.add<GpuWorlds>(GPU_WORLDS,n*64);
        w->first=drawing.worldFrom;
        w->count=n;
        memcpy(w+1,&drawing.transforms[Drawing::WORLD+drawing.worldFrom],n*64);
        drawing.worldFrom=drawing.worldTo=0;
    }
    if (d.fixed.flags & GPU_LIGHTING_USED) sendLighting(d);
    if (d.vertexShader) sendConstants(0,drawing.vertex->program.constants);
    if (d.pixelShader) sendConstants(1,drawing.pixel->program.constants);
}
static WORD halfOf(float f) {
    DWORD d;
    memcpy(&d,&f,4);
    const WORD sign=d>>16&0x8000;
    const float size=fabsf(f);
    if (size!=size) return sign|0x7e00;
    if (size>=65520) return sign|0x7c00;
    if (size<6.103515625e-5f) return sign|WORD(size*16777216+0.5f);
    d=(d & 0x7fffffff)+0x1000;
    return sign|WORD((d>>13)-(112<<10));
}
// Four floats as an element of a vertex. Returns its size.
static UINT storeElement(BYTE type,const float *v,BYTE *to) {
    auto limited=[](float f,float low,float high) { return f>low ? f<high ? f : high : low; };
    auto nearest=[](float f) { return LONG(floorf(f+0.5f)); };
    if (type<=D3DDECLTYPE_FLOAT4) { memcpy(to,v,(type+1)*4); return (type+1)*4; }
    if (type==D3DDECLTYPE_D3DCOLOR || type==D3DDECLTYPE_UBYTE4 || type==D3DDECLTYPE_UBYTE4N) {
        static constexpr BYTE order[]={2,1,0,3};
        for (int i=0;i<4;i++) to[type==D3DDECLTYPE_D3DCOLOR ? order[i] : i]=BYTE(nearest(type==D3DDECLTYPE_UBYTE4 ? limited(v[i],0,255) : limited(v[i],0,1)*255));
        return 4;
    }
    if (type==D3DDECLTYPE_UDEC3 || type==D3DDECLTYPE_DEC3N) {
        DWORD all=0;
        for (int i=0;i<3;i++) all|=DWORD((type==D3DDECLTYPE_UDEC3 ? nearest(limited(v[i],0,1023)) : nearest(limited(v[i],-1,1)*511)) & 1023)<<(i*10);
        memcpy(to,&all,4);
        return 4;
    }
    const int count=type==D3DDECLTYPE_SHORT2 || type==D3DDECLTYPE_SHORT2N || type==D3DDECLTYPE_USHORT2N || type==D3DDECLTYPE_FLOAT16_2 ? 2 : 4;
    for (int i=0;i<count;i++) {
        const WORD one=type==D3DDECLTYPE_SHORT2 || type==D3DDECLTYPE_SHORT4 ? nearest(limited(v[i],-32768,32767)) :
                       type==D3DDECLTYPE_SHORT2N || type==D3DDECLTYPE_SHORT4N ? nearest(limited(v[i],-1,1)*32767) :
                       type==D3DDECLTYPE_USHORT2N || type==D3DDECLTYPE_USHORT4N ? nearest(limited(v[i],0,1)*65535) : halfOf(v[i]);
        memcpy(to+i*2,&one,2);
    }
    return count*2;
}
static UINT elementSize(BYTE type) {
    static constexpr BYTE sizes[]={4,8,12,16,4,4,4,8,4,4,8,4,8,4,4,4,8};
    return type<sizeof sizes ? sizes[type] : 0;
}
// Whether a vertex shader makes a value for the next stage.
static bool shaderWrites(const dxso::Program &p,uint32_t usage,uint32_t index) {
    if (p.major==3) {
        for (auto &e : p.declarations) if (e.reg.kind==dxso::OUTPUT && uint32_t(e.usage)==usage && uint32_t(e.index)==index) return true;
        return false;
    }
    bool found=false;
    p.each([&](const dxso::Instruction &i) {
        const auto &r=i.to.reg;
        if (!i.stores) return;
        if (r.kind==dxso::RASTOUT) found|=!index && usage==(r.index==0 ? D3DDECLUSAGE_POSITION : r.index==1 ? D3DDECLUSAGE_FOG : D3DDECLUSAGE_PSIZE);
        if (r.kind==dxso::ATTROUT) found|=usage==D3DDECLUSAGE_COLOR && index==uint32_t(r.index);
        if (r.kind==dxso::OUTPUT) found|=usage==D3DDECLUSAGE_TEXCOORD && index==uint32_t(r.index);
    });
    return found;
}
// Vertices go through the vertex side and into a buffer of the program. Values that the vertex side does not make
// are copied from the source, or stay as they are with D3DPV_DONOTCOPYDATA.
static void traceProcess(const char *line) {
    static std::vector<std::string> seen;
    if (seen.size()>200 || std::find(seen.begin(),seen.end(),line)!=seen.end()) return;
    seen.push_back(line);
    std::fprintf(stderr,"trace process %s\n",line);
}
HRESULT WINAPI Device::ProcessVertices(UINT first,UINT at,UINT count,IDirect3DVertexBuffer9 *to,IDirect3DVertexDeclaration9 *layout,DWORD flags) {
    auto b=static_cast<VertexBuffer *>(to);
    if (host.trace) {
        char line[300];
        int n=std::snprintf(line,sizeof line,"flags=%lx vs=%u fvf=%lx target fvf=%lx usage=%lx pool=%d locks=%ld layout",flags,drawing.vertex ? drawing.vertex->id : 0,
                            drawing.fvf,b ? b->desc.FVF : 0,b ? b->desc.Usage : 0,b ? int(b->desc.Pool) : -1,b ? b->locks : 0);
        if (layout) for (auto &e : static_cast<Declaration *>(layout)->elements) n+=std::snprintf(line+n,sizeof line-n," %d:%d:%d.%d",e.Offset,e.Type,e.Usage,e.UsageIndex);
        traceProcess(line);
    }
    if (!b || b->locks || !drawing.declaration || (flags & ~DWORD(D3DPV_DONOTCOPYDATA)) || (!layout && !b->desc.FVF)) return D3DERR_INVALIDCALL;
    const auto elements=layout ? static_cast<Declaration *>(layout)->elements : elementsOf(b->desc.FVF);
    UINT stride=0;
    for (auto &e : elements) {
        if (e.Stream) return D3DERR_INVALIDCALL;
        stride=std::max<UINT>(stride,e.Offset+elementSize(e.Type));
    }
    if (!stride || uint64_t(at+uint64_t(count))*stride>b->desc.Size) return D3DERR_INVALIDCALL;
    if (!count) return D3D_OK;
    GpuProcess p{};
    auto &d=p.draw;
    d.primitive=D3DPT_POINTLIST;
    d.copies=1;
    // A pixel shader has no say here.
    PixelShader *pixel=drawing.pixel;
    drawing.pixel=nullptr;
    const bool usable=fill(d,{},false);
    drawing.pixel=pixel;
    if (!usable) return D3DERR_INVALIDCALL;
    d.fixed.flags&=~(GPU_FLAT|7u<<GPU_PLANES);
    memset(d.fixed.color,0,sizeof d.fixed.color); // One set of code for all pixel states
    memset(d.fixed.alpha,0,sizeof d.fixed.alpha);
    d.fixed.alphaTest=0;
    // The second color carries the fog in its alpha.
    const bool fog=states[D3DRS_FOGENABLE] && !states[D3DRS_FOGTABLEMODE] && (d.vertexShader || states[D3DRS_FOGVERTEXMODE]);
    struct Part { UINT offset; BYTE type; uint32_t output; bool place; int fog; };
    std::vector<Part> parts;
    struct Copy { const D3DVERTEXELEMENT9 *from; UINT offset, size; };
    std::vector<Copy> copies;
    auto output=[&](uint32_t usage) {
        for (uint32_t i=0;i<p.outputs;i++) if (p.usages[i]==usage) return int(i);
        if (p.outputs==GPU_OUTPUTS) return -1;
        p.usages[p.outputs]=usage;
        return int(p.outputs++);
    };
    const bool keep=flags & D3DPV_DONOTCOPYDATA;
    auto copied=[&](const D3DVERTEXELEMENT9 &e) {
        if (!keep) for (auto &s : drawing.declaration->elements)
            if (s.Usage==e.Usage && s.UsageIndex==e.UsageIndex && s.Type==e.Type && drawing.streams[s.Stream].buffer) copies.push_back({&s,e.Offset,elementSize(e.Type)});
    };
    for (auto &e : elements) {
        uint32_t usage=e.Usage;
        const uint32_t index=e.UsageIndex;
        if (usage==D3DDECLUSAGE_POSITIONT) usage=D3DDECLUSAGE_POSITION;
        const bool color=usage==D3DDECLUSAGE_COLOR && index<2, coordinate=usage==D3DDECLUSAGE_TEXCOORD && index<8;
        const bool dimmed=color && index && fog;
        if (d.vertexShader && !dimmed && !shaderWrites(drawing.vertex->program,usage,index)) { copied(e); continue; }
        // The fixed pipeline makes no other values.
        if (!d.vertexShader && !(color || coordinate || (!index && (usage==D3DDECLUSAGE_POSITION || usage==D3DDECLUSAGE_PSIZE || usage==D3DDECLUSAGE_FOG)))) { copied(e); continue; }
        if (keep && !d.vertexShader && ((color && !(d.fixed.flags & GPU_LIT) && !(index && fog)) || (coordinate && !(d.fixed.coord[index]>>GPU_COORD_SOURCE)) ||
                     (usage==D3DDECLUSAGE_PSIZE && !(d.fixed.flags & GPU_POINT_SCALE)))) continue;
        const int from=output(usage|index<<8), dark=dimmed ? output(D3DDECLUSAGE_FOG) : -1;
        if (from<0) { missing("more than 16 processed values"); break; }
        parts.push_back({e.Offset,e.Type,uint32_t(from),e.Usage==D3DDECLUSAGE_POSITIONT || (e.Usage==D3DDECLUSAGE_POSITION && !index && !d.vertexShader),dark});
    }
    for (auto &c : copies) {
        auto &s=drawing.streams[c.from->Stream];
        s.buffer->current();
        for (UINT i=0;i<count;i++) {
            const uint64_t from=s.offset+uint64_t(first+i)*s.stride+c.from->Offset;
            if (from+c.size<=s.buffer->bytes.size()) memcpy(b->bytes.data()+size_t(at+i)*stride+c.offset,s.buffer->bytes.data()+from,c.size);
        }
    }
    if (!parts.empty()) sendState(d);
    // Metal can write floats and colors into the buffer itself. Nothing has to wait then.
    bool direct=copies.empty() && !parts.empty() && !(stride%4) && count<=1u<<20 && !Shared::find(b->id);
    for (auto &part : parts) direct&=part.type<=D3DDECLTYPE_D3DCOLOR && !(part.offset%4);
    for (auto &s : drawing.streams) direct&=s.buffer!=b;
    if (direct) {
        p.target=b->id;
        p.start=at*stride;
        p.stride=stride;
        for (auto &part : parts) p.stored[p.stores++]={part.offset,part.type,part.output,part.place,uint32_t(part.fog+1)};
        const bool flat=d.fixed.flags & GPU_PRETRANSFORMED;
        const float screen[]={float(viewport.X),float(viewport.Y),viewport.Width/2.f,viewport.Height/2.f,flat ? 0 : viewport.MinZ,flat ? 1 : viewport.MaxZ-viewport.MinZ};
        memcpy(p.screen,screen,sizeof screen);
        d.first=first;
        d.count=count;
        auto to=host.add<GpuProcess>(GPU_PROCESS);
        d.head=to->draw.head;
        *to=p;
        b->ahead=true;
        return D3D_OK;
    }
    b->current();
    const float width=viewport.Width/2.f, height=viewport.Height/2.f, deep=viewport.MaxZ-viewport.MinZ;
    std::vector<float> rows;
    for (UINT done=0;done<count && !parts.empty();done+=d.count) {
        d.first=first+done;
        d.count=std::min(count-done,1u<<16);
        if (!host.process(p,rows)) return D3DERR_DRIVERINTERNALERROR;
        for (UINT i=0;i<d.count;i++) for (auto &part : parts) {
            const float *from=rows.data()+(size_t(i)*p.outputs+part.output)*4;
            float v[4];
            memcpy(v,from,16);
            // A shader can also hand over places in the world, for a layout that is not on the screen.
            if (part.place) {
                const float w=v[3]!=0 ? 1/v[3] : 1;
                v[0]=viewport.X+(v[0]*w+1)*width;
                v[1]=viewport.Y+(1-v[1]*w)*height;
                v[2]=(d.fixed.flags & GPU_PRETRANSFORMED) ? v[2]*w : viewport.MinZ+v[2]*w*deep;
                v[3]=w;
            }
            if (part.fog>=0) v[3]=rows[(size_t(i)*p.outputs+part.fog)*4];
            storeElement(part.type,v,b->bytes.data()+size_t(at+done+i)*stride+part.offset);
        }
    }
    host.write(b->id,at*stride,b->bytes.data()+at*stride,count*stride,0);
    return D3D_OK;
}
HRESULT Device::draw(D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const Inline &given) {
    if (DWORD(type)<D3DPT_POINTLIST || DWORD(type)>D3DPT_TRIANGLEFAN || !drawing.declaration || drawing.declaration->elements.empty())
        return D3DERR_INVALIDCALL;
    if (!count) return D3D_OK;
    if (count>1u<<24 || lost) return lost ? D3D_OK : D3DERR_INVALIDCALL;
    if (HRESULT hr; patches>1 && roundedDraw(type,first,count,base,indexSize,given,hr)) return hr;
    if (!unwrapped) {
        DWORD wraps=0;
        for (DWORD i=0;i<16;i++) wraps|=states[i<8 ? D3DRS_WRAP0+i : D3DRS_WRAP8+i-8]&15;
        if (HRESULT hr; (wraps || dashed(type)) && wrappedDraw(type,first,count,base,indexSize,given,hr)) return hr;
    }
    GpuDraw d{};
    d.targets[0]={target->id,target->level};
    for (int i=0;i<3;i++) if (others[i]) d.targets[i+1]={others[i]->id,others[i]->level};
    if (depth) d.depth={depth->id,0};
    drawnInto(target);
    for (auto o : others) drawnInto(o);
    d.primitive=type;
    d.first=first;
    d.count=count;
    if (states[D3DRS_FILLMODE]==D3DFILL_POINT && type>=D3DPT_TRIANGLELIST) {
        // Only the corners. A corner that several triangles share is drawn again, at the same place.
        d.primitive=D3DPT_POINTLIST;
        d.count=gpu_vertices(type,count);
    }
    d.base=base;
    // Only indexed draws can repeat. The first stream says how often.
    const DWORD often=drawing.streams[0].frequency;
    d.copies=indexSize && !given.vertices && (often & D3DSTREAMSOURCE_INDEXEDDATA) ? std::min(std::max(often & 0x3fffffff,1ul),1ul<<20) : 1;
    d.indexBytes=indexSize;
    if (indexSize && !given.indices) d.indices=drawing.indices->id;
    d.vertexBytes=(given.vertexBytes+3)&~3u;
    d.inlineIndexBytes=(given.indexBytes+3)&~3u;
    const bool visible=viewport.Width && viewport.Height && fill(d,given);
    if (host.trace) traceDraw(d,visible);
    if (!visible) return D3D_OK;
    sendState(d);
    auto to=host.add<GpuDraw>(GPU_DRAW,d.vertexBytes+d.inlineIndexBytes);
    d.head=to->head;
    *to=d;
    auto bytes=reinterpret_cast<BYTE *>(to+1);
    if (given.vertices) memcpy(bytes,given.vertices,given.vertexBytes);
    if (given.indices) memcpy(bytes+d.vertexBytes,given.indices,given.indexBytes);
    return D3D_OK;
}
HRESULT WINAPI Device::DrawPrimitive(D3DPRIMITIVETYPE type,UINT first,UINT count) { return draw(type,first,count,0,0,{}); }
HRESULT WINAPI Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type,INT base,UINT,UINT,UINT first,UINT count) {
    if (!drawing.indices) return D3DERR_INVALIDCALL;
    return draw(type,first,count,base,drawing.indices->desc.Format==D3DFMT_INDEX32 ? 4 : 2,{});
}
HRESULT WINAPI Device::DrawPrimitiveUP(D3DPRIMITIVETYPE type,UINT count,const void *vertices,UINT stride) {
    if (!vertices || !stride || count>1u<<24) return D3DERR_INVALIDCALL;
    const HRESULT hr=draw(type,0,count,0,0,{vertices,gpu_vertices(type,count)*stride,stride,nullptr,0});
    if (SUCCEEDED(hr)) SetStreamSource(0,nullptr,0,0);
    return hr;
}
HRESULT WINAPI Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type,UINT least,UINT number,UINT count,const void *indices,D3DFORMAT format,
                                              const void *vertices,UINT stride) {
    if (!vertices || !indices || !stride || count>1u<<24 || (format!=D3DFMT_INDEX16 && format!=D3DFMT_INDEX32)) return D3DERR_INVALIDCALL;
    const UINT size=format==D3DFMT_INDEX32 ? 4 : 2;
    const HRESULT hr=draw(type,0,count,0,size,{vertices,(least+number)*stride,stride,indices,gpu_vertices(type,count)*size});
    if (SUCCEEDED(hr)) {
        SetStreamSource(0,nullptr,0,0);
        SetIndices(nullptr);
    }
    return hr;
}
