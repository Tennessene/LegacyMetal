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
    Drawing::swap(drawing.indices,static_cast<IndexBuffer *>(buffer));
    return D3D_OK;
}
HRESULT WINAPI Device::GetIndices(IDirect3DIndexBuffer9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    if ((*out=drawing.indices)) (*out)->AddRef();
    return D3D_OK;
}

HRESULT WINAPI Device::SetTexture(DWORD stage,IDirect3DBaseTexture9 *texture) {
    if (stage>=GPU_STAGES) {
        if (texture) missing("SetTexture beyond stage 7");
        return stage<16 || (stage>=D3DDMAPSAMPLER && stage<=D3DVERTEXTEXTURESAMPLER3) ? D3D_OK : D3DERR_INVALIDCALL;
    }
    auto t=static_cast<Texture *>(texture);
    if (t && !t->id) return D3DERR_INVALIDCALL;
    Drawing::swap(drawing.textures[stage],t);
    return D3D_OK;
}
HRESULT WINAPI Device::GetTexture(DWORD stage,IDirect3DBaseTexture9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (stage>=GPU_STAGES) return D3D_OK;
    if ((*out=drawing.textures[stage])) (*out)->AddRef();
    return D3D_OK;
}
HRESULT WINAPI Device::SetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD value) {
    if (stage<GPU_STAGES && DWORD(type)<33) drawing.stages[stage][type]=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD *out) {
    if (!out || stage>=GPU_STAGES || DWORD(type)>=33) return D3DERR_INVALIDCALL;
    *out=drawing.stages[stage][type];
    return D3D_OK;
}
HRESULT WINAPI Device::SetSamplerState(DWORD stage,D3DSAMPLERSTATETYPE type,DWORD value) {
    if (stage<GPU_STAGES && DWORD(type)<14) drawing.samplers[stage][type]=value;
    return D3D_OK;
}
HRESULT WINAPI Device::GetSamplerState(DWORD stage,D3DSAMPLERSTATETYPE type,DWORD *out) {
    if (!out || stage>=GPU_STAGES || DWORD(type)>=14) return D3DERR_INVALIDCALL;
    *out=drawing.samplers[stage][type];
    return D3D_OK;
}
HRESULT WINAPI Device::SetTransform(D3DTRANSFORMSTATETYPE type,const D3DMATRIX *m) {
    const int slot=Drawing::slotOf(type);
    if (!m) return D3DERR_INVALIDCALL;
    if (slot<0) missing("SetTransform with more than four world matrices");
    else drawing.transforms[slot]=*m;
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
    // Vertex layout. Elements the fixed pipeline has no use for are left out.
    for (auto &e : drawing.declaration->elements) {
        uint32_t location;
        if (!e.UsageIndex && (e.Usage==D3DDECLUSAGE_POSITION || e.Usage==D3DDECLUSAGE_POSITIONT)) location=GPU_POSITION;
        else if (!e.UsageIndex && e.Usage==D3DDECLUSAGE_NORMAL) location=GPU_NORMAL;
        else if (e.Usage==D3DDECLUSAGE_COLOR && e.UsageIndex<2) location=GPU_DIFFUSE+e.UsageIndex;
        else if (!e.UsageIndex && e.Usage==D3DDECLUSAGE_PSIZE) location=GPU_POINT_SIZE;
        else if (e.Usage==D3DDECLUSAGE_TEXCOORD && e.UsageIndex<8) location=GPU_TEXCOORD+e.UsageIndex;
        else continue;
        if (e.Usage==D3DDECLUSAGE_POSITIONT) d.fixed.flags|=GPU_PRETRANSFORMED;
        auto &s=drawing.streams[e.Stream];
        if (given.vertices ? e.Stream!=0 : !s.buffer) {
            if (location==GPU_POSITION) return false;
            continue;
        }
        if (d.elementCount==GPU_ELEMENTS) break;
        d.streams[e.Stream]=given.vertices ? GpuStream{0,0,given.stride} : GpuStream{s.buffer->id,s.offset,s.stride};
        d.elements[d.elementCount++]={e.Stream,e.Offset,e.Type,location};
    }
    const bool screen=d.fixed.flags & GPU_PRETRANSFORMED;

    // Position
    auto &c=d.constants;
    auto &v=viewport;
    const D3DMATRIX all=product(product(drawing.transforms[10],drawing.transforms[0]),drawing.transforms[1]);
    memcpy(c.transform,&all,sizeof c.transform);
    c.origin[0]=v.X; c.origin[1]=v.Y;
    c.size[0]=v.Width; c.size[1]=v.Height;
    c.half[0]=63.f/64/v.Width; c.half[1]=-63.f/64/v.Height;
    const float view[]={float(v.X),float(v.Y),float(v.Width),float(v.Height),screen ? 0 : v.MinZ,screen ? 1 : v.MaxZ};
    memcpy(d.viewport,view,sizeof view);
    RECT area={LONG(v.X),LONG(v.Y),LONG(v.X+v.Width),LONG(v.Y+v.Height)}, whole=target->bounds();
    if (!IntersectRect(&area,&area,&whole) || (states[D3DRS_SCISSORTESTENABLE] && !IntersectRect(&area,&area,&scissor))) return false;
    d.scissor=boxOf(area);
    memcpy(&c.pointSize,&states[D3DRS_POINTSIZE],4);

    // Texture stages
    colorOf(states[D3DRS_TEXTUREFACTOR],c.factor);
    for (DWORD i=0;i<GPU_STAGES;i++) {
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
        d.fixed.coord[i]=s[D3DTSS_RESULTARG]==D3DTA_TEMP ? 512 : 0;
        colorOf(s[D3DTSS_CONSTANT],c.constant[i]);
        if (!t || !(colorTexture || alphaTexture)) continue;
        if (s[D3DTSS_TEXCOORDINDEX]>7) missing("generated texture coordinates");
        if (s[D3DTSS_TEXTURETRANSFORMFLAGS]) missing("texture coordinate transforms");
        d.fixed.coord[i]|=256|(s[D3DTSS_TEXCOORDINDEX]&7);
        const auto &p=drawing.samplers[i];
        const DWORD border=p[D3DSAMP_BORDERCOLOR];
        if (p[D3DSAMP_SRGBTEXTURE]) missing("sRGB textures");
        auto filter=[](DWORD f) { return f>D3DTEXF_ANISOTROPIC ? DWORD(D3DTEXF_LINEAR) : f; };
        d.textures[i]={t->id,gpu_sampler(p[D3DSAMP_ADDRESSU]&7,p[D3DSAMP_ADDRESSV]&7,p[D3DSAMP_ADDRESSW]&7,filter(p[D3DSAMP_MAGFILTER]),
            filter(p[D3DSAMP_MINFILTER]),std::min<DWORD>(filter(p[D3DSAMP_MIPFILTER]),2),
            std::min<DWORD>(std::max(p[D3DSAMP_MAXMIPLEVEL],t->lod),15),std::min<DWORD>(p[D3DSAMP_MAXANISOTROPY],16),
            border>>24<128 ? 0 : (border&0xff)>=128 ? 2 : 1)};
        if (border && border!=0xff000000 && border!=0xffffffff && (p[D3DSAMP_ADDRESSU]==D3DTADDRESS_BORDER || p[D3DSAMP_ADDRESSV]==D3DTADDRESS_BORDER))
            missing("border colors other than black and white");
        memcpy(&c.bias[i],&p[D3DSAMP_MIPMAPLODBIAS],4);
    }

    // Output
    if (states[D3DRS_SHADEMODE]==D3DSHADE_FLAT) d.fixed.flags|=GPU_FLAT;
    if (states[D3DRS_SPECULARENABLE]) d.fixed.flags|=GPU_ADD_SPECULAR;
    if (states[D3DRS_ALPHATESTENABLE] && states[D3DRS_ALPHAFUNC]<D3DCMP_ALWAYS) {
        d.fixed.alphaTest=states[D3DRS_ALPHAFUNC];
        c.alphaRef=states[D3DRS_ALPHAREF]&255;
    }
    d.cull=states[D3DRS_CULLMODE];
    d.fill=states[D3DRS_FILLMODE];
    d.mask=states[D3DRS_COLORWRITEENABLE]&15;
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
    if (states[D3DRS_LIGHTING] && !screen) missing("lighting");
    if (states[D3DRS_FOGENABLE]) missing("fog");
    if (states[D3DRS_SRGBWRITEENABLE]) missing("sRGB writes");
    return true;
}
HRESULT Device::draw(D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const Inline &given) {
    if (DWORD(type)<D3DPT_POINTLIST || DWORD(type)>D3DPT_TRIANGLEFAN || !drawing.declaration || drawing.declaration->elements.empty())
        return D3DERR_INVALIDCALL;
    if (!count) return D3D_OK;
    if (count>1u<<24 || lost) return lost ? D3D_OK : D3DERR_INVALIDCALL;
    GpuDraw d{};
    d.target=target->id;
    d.targetLevel=target->level;
    d.primitive=type;
    d.first=first;
    d.count=count;
    d.base=base;
    d.indexBytes=indexSize;
    if (indexSize && !given.indices) d.indices=drawing.indices->id;
    d.vertexBytes=(given.vertexBytes+3)&~3u;
    d.inlineIndexBytes=(given.indexBytes+3)&~3u;
    if (!viewport.Width || !viewport.Height || !fill(d,given)) return D3D_OK; // Nothing would be visible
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
