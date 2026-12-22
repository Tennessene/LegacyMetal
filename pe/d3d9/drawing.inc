// Resources and draws of the device. Part of d3d9.cpp.

Texture::Texture(Device *owner,const Format *format,const D3DSURFACE_DESC &top,UINT count)
    : Child(owner), usage(top.Usage), pool(top.Pool) {
    if (pool!=D3DPOOL_SYSTEMMEM && pool!=D3DPOOL_SCRATCH) {
        id=Host::newId();
        device->host.create(id,format->gpu,top.Width,top.Height,count);
    }
    for (UINT i=0;i<count;i++) {
        D3DSURFACE_DESC d=top;
        d.Width=std::max(top.Width>>i,1u);
        d.Height=std::max(top.Height>>i,1u);
        levels.push_back(new Surface(this,format,d,id,i));
    }
}
Texture::~Texture() {
    for (auto l : levels) delete l;
    if (id) device->host.destroy(id);
}
template<class Derived,class Base,class Desc> Memory<Derived,Base,Desc>::Memory(Device *owner,const Desc &d)
    : Child<Derived,Base>(owner), desc(d), id(Host::newId()), bytes(d.Size) {
    auto made=owner->host.template add<GpuBuffer>(GPU_BUFFER);
    made->id=id;
    made->size=d.Size;
}
template<class Derived,class Base,class Desc> Memory<Derived,Base,Desc>::~Memory() { this->device->host.destroy(id); }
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
    const std::string why=dxso::parse(reinterpret_cast<const uint32_t *>(code),1<<20,p);
    if (!why.empty() || p.vertex!=vertex) {
        std::fprintf(stderr,"LegacyMetal refused shader %08lx: %s\n",code[0],why.empty() ? "wrong stage" : why.c_str());
        return D3DERR_INVALIDCALL;
    }
    if (vertex && !p.samplers.empty()) missing("textures in vertex shaders");
    std::vector<DWORD> tokens(code,code+p.length);
    auto made=new(std::nothrow) Kind(device,std::move(tokens),std::move(p));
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
    if (!data || !inside(first,count,stage ? 224 : 256)) return D3DERR_INVALIDCALL;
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
    if (!out || !inside(first,count,stage ? 224 : 256)) return D3DERR_INVALIDCALL;
    memcpy(out,drawing.constants[stage].floats[first],count*16);
    return D3D_OK;
}
HRESULT Device::setIntegers(int stage,UINT first,const int *data,UINT count) {
    if (!data || !inside(first,count,16)) return D3DERR_INVALIDCALL;
    if (recording) {
        for (UINT i=0;i<count;i++) record(Kept::Integers,stage,first+i,data+i*4,16);
        return D3D_OK;
    }
    memcpy(drawing.constants[stage].integers[first],data,count*16);
    drawing.constants[stage].newIntegers=true;
    return D3D_OK;
}
HRESULT Device::getIntegers(int stage,UINT first,int *out,UINT count) {
    if (!out || !inside(first,count,16)) return D3DERR_INVALIDCALL;
    memcpy(out,drawing.constants[stage].integers[first],count*16);
    return D3D_OK;
}
HRESULT Device::setFlags(int stage,UINT first,const WINBOOL *data,UINT count) {
    if (!data || !inside(first,count,16)) return D3DERR_INVALIDCALL;
    auto &c=drawing.constants[stage];
    if (recording) {
        for (UINT i=0;i<count;i++) record(Kept::Flags,stage,first+i,data+i,4);
        return D3D_OK;
    }
    for (UINT i=0;i<count;i++) c.flags=(c.flags & ~(1u<<(first+i)))|(data[i] ? 1u<<(first+i) : 0);
    c.newFlags=true;
    return D3D_OK;
}
HRESULT Device::getFlags(int stage,UINT first,WINBOOL *out,UINT count) {
    if (!out || !inside(first,count,16)) return D3DERR_INVALIDCALL;
    for (UINT i=0;i<count;i++) out[i]=drawing.constants[stage].flags>>(first+i)&1;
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
    if (c.newIntegers) send(GPU_INTEGERS,0,16,c.integers,sizeof c.integers);
    if (c.newFlags) send(GPU_FLAGS,0,1,&c.flags,4);
    c.newIntegers=c.newFlags=false;
}

static bool goodPool(D3DPOOL pool,DWORD usage) {
    return DWORD(pool)<=D3DPOOL_SCRATCH && !(pool==D3DPOOL_MANAGED && (usage & (D3DUSAGE_DYNAMIC|D3DUSAGE_RENDERTARGET)));
}
HRESULT WINAPI Device::CreateTexture(UINT w,UINT h,UINT count,DWORD usage,D3DFORMAT name,D3DPOOL pool,IDirect3DTexture9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    auto format=findFormat(name);
    if (!format) return D3DERR_INVALIDCALL;
    UINT full=1;
    while (std::max(w,h)>>full) full++;
    if (usage & D3DUSAGE_AUTOGENMIPMAP) {
        // Announced as unavailable, so the texture has one level.
        if (count>1) return D3DERR_INVALIDCALL;
        count=1;
    }
    if (!count) count=full;
    const bool target=usage & D3DUSAGE_RENDERTARGET;
    if (shared || !w || !h || w>LM_MAX_DIM || h>LM_MAX_DIM || count>full || !goodPool(pool,usage) || pool==D3DPOOL_SCRATCH ||
        (target && (!format->target || pool!=D3DPOOL_DEFAULT)) || (gpu_blocks(format->gpu) && (w%4 || h%4)) ||
        (usage & ~(D3DUSAGE_RENDERTARGET|D3DUSAGE_DYNAMIC|D3DUSAGE_AUTOGENMIPMAP))) return D3DERR_INVALIDCALL;
    auto made=new(std::nothrow) Texture(this,format,{name,D3DRTYPE_SURFACE,usage,pool,D3DMULTISAMPLE_NONE,0,w,h},count);
    if (!made) return E_OUTOFMEMORY;
    if (target) for (auto l : made->levels) clear(l,l->bounds(),0);
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::UpdateTexture(IDirect3DBaseTexture9 *from,IDirect3DBaseTexture9 *to) {
    auto a=static_cast<Texture *>(from), b=static_cast<Texture *>(to);
    if (!a || !b || a->pool!=D3DPOOL_SYSTEMMEM || b->pool!=D3DPOOL_DEFAULT) return D3DERR_INVALIDCALL;
    // The source may have larger levels that the target leaves out.
    size_t skip=0;
    auto &first=b->levels[0]->desc;
    while (skip<a->levels.size() && (a->levels[skip]->desc.Width!=first.Width || a->levels[skip]->desc.Height!=first.Height)) skip++;
    if (a->levels[0]->format!=b->levels[0]->format || a->levels.size()<skip+b->levels.size()) return D3DERR_INVALIDCALL;
    for (size_t i=0;i<b->levels.size();i++) {
        auto s=a->levels[skip+i], t=b->levels[i];
        host.upload(b->id,i,s->format->gpu,boxOf(s->bounds()),s->at(0,0),s->pitch);
        if (t->kept) t->memory=s->memory;
    }
    return D3D_OK;
}
HRESULT WINAPI Device::CreateVertexBuffer(UINT size,DWORD usage,DWORD fvf,D3DPOOL pool,IDirect3DVertexBuffer9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (shared || !size || size>LM_GPU_MAX_BATCH/2 || !goodPool(pool,usage) || pool==D3DPOOL_SCRATCH) return D3DERR_INVALIDCALL;
    auto made=new(std::nothrow) VertexBuffer(this,{D3DFMT_VERTEXDATA,D3DRTYPE_VERTEXBUFFER,usage,pool,size,fvf});
    if (!made) return E_OUTOFMEMORY;
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::CreateIndexBuffer(UINT size,DWORD usage,D3DFORMAT format,D3DPOOL pool,IDirect3DIndexBuffer9 **out,HANDLE *shared) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (shared || !size || size>LM_GPU_MAX_BATCH/2 || !goodPool(pool,usage) || pool==D3DPOOL_SCRATCH ||
        (format!=D3DFMT_INDEX16 && format!=D3DFMT_INDEX32)) return D3DERR_INVALIDCALL;
    auto made=new(std::nothrow) IndexBuffer(this,{format,D3DRTYPE_INDEXBUFFER,usage,pool,size});
    if (!made) return E_OUTOFMEMORY;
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
    auto made=new(std::nothrow) Declaration(this,std::move(list));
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
        made=new(std::nothrow) Declaration(this,elementsOf(fvf));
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
    if (stage>=GPU_SAMPLERS) {
        if (texture) missing("textures for the vertex stage");
        return (stage>=D3DDMAPSAMPLER && stage<=D3DVERTEXTEXTURESAMPLER3) ? D3D_OK : D3DERR_INVALIDCALL;
    }
    auto t=static_cast<Texture *>(texture);
    if (t && !t->id) return D3DERR_INVALIDCALL;
    if (record(Kept::Texture,stage,0,nullptr,0,t)) return D3D_OK;
    Drawing::swap(drawing.textures[stage],t);
    return D3D_OK;
}
HRESULT WINAPI Device::GetTexture(DWORD stage,IDirect3DBaseTexture9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (stage>=GPU_SAMPLERS) return D3D_OK;
    if ((*out=drawing.textures[stage])) (*out)->AddRef();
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
    if (stage<GPU_SAMPLERS && DWORD(type)<14 && !record(Kept::Sampler,stage,type,&value,4)) drawing.samplers[stage][type]=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetSamplerState(DWORD stage,D3DSAMPLERSTATETYPE type,DWORD *out) {
    if (!out || stage>=GPU_SAMPLERS || DWORD(type)>=14) return D3DERR_INVALIDCALL;
    *out=drawing.samplers[stage][type];
    return D3D_OK;
}
HRESULT WINAPI Device::SetTransform(D3DTRANSFORMSTATETYPE type,const D3DMATRIX *m) {
    const int slot=Drawing::slotOf(type);
    if (!m) return D3DERR_INVALIDCALL;
    if (slot<0) missing("SetTransform with more than four world matrices");
    else if (!record(Kept::Transform,slot,0,m,sizeof *m)) drawing.transforms[slot]=*m;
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
            case Kept::Flags: i.words[0]=g.constants[i.a].flags>>i.b&1; break;
            case Kept::Viewport: take(&device->viewport,sizeof device->viewport); break;
            case Kept::Scissor: take(&device->scissor,sizeof device->scissor); break;
            case Kept::Material: if (i.a) take(&g.material.Power,4); else take(&g.material,64); break;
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
            case Kept::Transform: memcpy(&g.transforms[i.a],w,64); break;
            case Kept::Texture: Drawing::swap(g.textures[i.a],static_cast<Texture *>(i.object)); break;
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
        }
    }
    return D3D_OK;
}
HRESULT WINAPI Device::CreateStateBlock(D3DSTATEBLOCKTYPE type,IDirect3DStateBlock9 **out) {
    if (!out || type<D3DSBT_ALL || type>D3DSBT_VERTEXSTATE || recording) return D3DERR_INVALIDCALL;
    *out=nullptr;
    auto made=new(std::nothrow) StateBlock(this);
    if (!made) return E_OUTOFMEMORY;
    made->list(type);
    if (type==D3DSBT_ALL) made->items.push_back({Kept::Material,1,0,{},nullptr});
    made->Capture();
    made->AddRef();
    *out=made;
    return D3D_OK;
}
HRESULT WINAPI Device::BeginStateBlock() {
    if (recording) return D3DERR_INVALIDCALL;
    recording=new(std::nothrow) StateBlock(this);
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
HRESULT WINAPI Query::GetData(void *out,DWORD size,DWORD flags) {
    if ((size && !out) || (flags & ~D3DGETDATA_FLUSH)) return D3DERR_INVALIDCALL;
    if (flags & D3DGETDATA_FLUSH) device->host.flush();
    const BOOL done=TRUE;
    if (out) memcpy(out,&done,std::min<DWORD>(size,sizeof done));
    return S_OK;
}
HRESULT WINAPI Device::CreateQuery(D3DQUERYTYPE type,IDirect3DQuery9 **out) {
    if (out) *out=nullptr;
    if (type!=D3DQUERYTYPE_EVENT) return D3DERR_NOTAVAILABLE;
    if (!out) return D3D_OK; // Only asking
    auto made=new(std::nothrow) Query(this);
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
bool Device::fill(GpuDraw &d,const Inline &given) {
    for (auto &e : drawing.declaration->elements) {
        if (e.Usage==D3DDECLUSAGE_POSITIONT) d.fixed.flags|=GPU_PRETRANSFORMED;
        auto &s=drawing.streams[e.Stream];
        if (given.vertices ? e.Stream!=0 : !s.buffer) continue;
        if (d.elementCount==GPU_ELEMENTS) { missing("more than 16 vertex elements"); break; }
        d.streams[e.Stream]=given.vertices ? GpuStream{0,0,given.stride} : GpuStream{s.buffer->id,s.offset,s.stride};
        d.elements[d.elementCount++]={e.Stream,e.Offset,e.Type,uint32_t(e.Usage)|uint32_t(e.UsageIndex)<<8};
    }
    if (!d.elementCount) return false;
    const bool screen=d.fixed.flags & GPU_PRETRANSFORMED;
    // Vertices in screen coordinates skip the vertex shader.
    if (drawing.vertex && !screen) d.vertexShader=drawing.vertex->id;
    if (drawing.pixel) d.pixelShader=drawing.pixel->id;

    // Position
    auto &c=d.uniforms;
    auto &v=viewport;
    const D3DMATRIX all=product(product(drawing.transforms[10],drawing.transforms[0]),drawing.transforms[1]);
    memcpy(c.transform,&all,sizeof c.transform);
    c.origin[0]=v.X; c.origin[1]=v.Y;
    c.size[0]=v.Width; c.size[1]=v.Height;
    c.half[0]=63.f/64/v.Width; c.half[1]=-63.f/64/v.Height;
    const float view[]={float(v.X),float(v.Y),float(v.Width),float(v.Height),screen ? 0 : v.MinZ,screen ? 1 : v.MaxZ};
    memcpy(d.viewport,view,sizeof view);
    RECT area={LONG(v.X),LONG(v.Y),LONG(v.X+v.Width),LONG(v.Y+v.Height)}, whole=target->bounds();
    for (auto o : {others[0],others[1],others[2],depth}) {
        RECT size;
        if (o && !IntersectRect(&whole,&whole,&(size=o->bounds()))) return false;
    }
    if (!IntersectRect(&area,&area,&whole) || (states[D3DRS_SCISSORTESTENABLE] && !IntersectRect(&area,&area,&scissor))) return false;
    d.scissor=boxOf(area);
    memcpy(&c.pointSize,&states[D3DRS_POINTSIZE],4);

    // Texture stages
    colorOf(states[D3DRS_TEXTUREFACTOR],c.factor);
    auto sampler=[&](DWORD i) {
        auto t=drawing.textures[i];
        const auto &p=drawing.samplers[i];
        const DWORD border=p[D3DSAMP_BORDERCOLOR];
        auto filter=[](DWORD f) { return f>D3DTEXF_ANISOTROPIC ? DWORD(D3DTEXF_LINEAR) : f; };
        d.textures[i]={t ? t->id : 0,gpu_sampler(p[D3DSAMP_ADDRESSU]&7,p[D3DSAMP_ADDRESSV]&7,p[D3DSAMP_ADDRESSW]&7,filter(p[D3DSAMP_MAGFILTER]),
            filter(p[D3DSAMP_MINFILTER]),std::min<DWORD>(filter(p[D3DSAMP_MIPFILTER]),2),
            std::min<DWORD>(std::max(p[D3DSAMP_MAXMIPLEVEL],t ? t->lod : 0),15),std::min<DWORD>(p[D3DSAMP_MAXANISOTROPY],16),
            border>>24<128 ? 0 : (border&0xff)>=128 ? 2 : 1,p[D3DSAMP_SRGBTEXTURE]!=0)};
        if (border && border!=0xff000000 && border!=0xffffffff && (p[D3DSAMP_ADDRESSU]==D3DTADDRESS_BORDER || p[D3DSAMP_ADDRESSV]==D3DTADDRESS_BORDER))
            missing("border colors other than black and white");
        memcpy(&c.bias[i],&p[D3DSAMP_MIPMAPLODBIAS],4);
    };
    for (DWORD i=0;i<GPU_STAGES;i++) {
        const auto &s=drawing.stages[i];
        // The fixed vertex stage picks the coordinates, also for a pixel shader.
        if (!d.vertexShader) d.fixed.coord[i]=s[D3DTSS_TEXCOORDINDEX]&7;
        const DWORD bump[]={D3DTSS_BUMPENVMAT00,D3DTSS_BUMPENVMAT01,D3DTSS_BUMPENVMAT10,D3DTSS_BUMPENVMAT11};
        for (int n=0;n<4;n++) memcpy(&c.bump[i][n],&s[bump[n]],4);
        memcpy(&c.light[i][0],&s[D3DTSS_BUMPENVLSCALE],4);
        memcpy(&c.light[i][1],&s[D3DTSS_BUMPENVLOFFSET],4);
    }
    if (drawing.pixel) for (auto &x : drawing.pixel->program.samplers) sampler(x.first);
    else for (DWORD i=0;i<GPU_STAGES;i++) {
        const auto &s=drawing.stages[i];
        DWORD op=s[D3DTSS_COLOROP], alpha=s[D3DTSS_ALPHAOP];
        if (op<=D3DTOP_DISABLE) break;
        if (op==D3DTOP_PREMODULATE || op==D3DTOP_BUMPENVMAP || op==D3DTOP_BUMPENVMAPLUMINANCE) missing("bump mapping and premodulation");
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
        if (s[D3DTSS_TEXCOORDINDEX]>7) missing("generated texture coordinates");
        if (s[D3DTSS_TEXTURETRANSFORMFLAGS]) missing("texture coordinate transforms");
        d.fixed.coord[i]|=256;
        sampler(i);
    }

    // Output
    if (states[D3DRS_SHADEMODE]==D3DSHADE_FLAT) d.fixed.flags|=GPU_FLAT;
    if (states[D3DRS_SPECULARENABLE] && !drawing.pixel) d.fixed.flags|=GPU_ADD_SPECULAR;
    if (states[D3DRS_ALPHATESTENABLE] && states[D3DRS_ALPHAFUNC]<D3DCMP_ALWAYS) {
        d.fixed.alphaTest=states[D3DRS_ALPHAFUNC];
        c.alphaRef=states[D3DRS_ALPHAREF]&255;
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
        const D3DMATRIX eye=product(drawing.transforms[10],drawing.transforms[0]);
        for (int i=0;i<4;i++) c.eyeDepth[i]=eye.m[i][2];
        if (states[D3DRS_RANGEFOGENABLE] && vertex && !table) missing("fog by range");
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
    if (states[D3DRS_LIGHTING] && !screen && !d.vertexShader) missing("lighting");
    return true;
}
HRESULT Device::draw(D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const Inline &given) {
    if (DWORD(type)<D3DPT_POINTLIST || DWORD(type)>D3DPT_TRIANGLEFAN || !drawing.declaration || drawing.declaration->elements.empty())
        return D3DERR_INVALIDCALL;
    if (!count) return D3D_OK;
    if (count>1u<<24 || lost) return lost ? D3D_OK : D3DERR_INVALIDCALL;
    GpuDraw d{};
    d.targets[0]={target->id,target->level};
    for (int i=0;i<3;i++) if (others[i]) d.targets[i+1]={others[i]->id,others[i]->level};
    if (depth) d.depth={depth->id,0};
    d.primitive=type;
    d.first=first;
    d.count=count;
    d.base=base;
    d.indexBytes=indexSize;
    if (indexSize && !given.indices) d.indices=drawing.indices->id;
    d.vertexBytes=(given.vertexBytes+3)&~3u;
    d.inlineIndexBytes=(given.indexBytes+3)&~3u;
    if (!viewport.Width || !viewport.Height || !fill(d,given)) return D3D_OK; // Nothing would be visible
    // The Metal side has one set of shader constants, whoever wrote them last.
    static Device *latest;
    if (latest!=this) for (auto &c : drawing.constants) c.all();
    latest=this;
    if (d.vertexShader) sendConstants(0,drawing.vertex->program.constants);
    if (d.pixelShader) sendConstants(1,drawing.pixel->program.constants);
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
