#pragma once

// State blocks. A block is a list of states with their values. Capture reads each listed
// state from the device again, and Apply sets it. While a program records, every Set call
// goes into the block and the device stays as it is.
enum class Kept : BYTE { Render, Stage, Sampler, Transform, Texture, Stream, Indices, Layout, Vertex, Pixel, Floats, Integers, Flags,
                         Viewport, Scissor, Material, Light, LightOn, Plane, Frequency };
struct StateBlock : Child<StateBlock,Direct3DStateBlock9Stubs> {
    struct Item {
        Kept kind;
        WORD a, b; // Stage or register, then the state
        DWORD words[26]; // A light is the largest
        void *object; // Held with a use
    };
    std::vector<Item> items;
    explicit StateBlock(Device *owner) : Child(owner) {}
    ~StateBlock() { for (auto &i : items) hold(i,nullptr); }
    bool blocksReset() const { return true; }
    static void hold(Item &i,void *next) {
        // Each kind has one type of object.
        auto change=[&](auto *type) {
            using T=std::remove_pointer_t<decltype(type)>;
            auto slot=static_cast<T *>(i.object);
            Drawing::swap(slot,static_cast<T *>(next));
        };
        switch (i.kind) {
            case Kept::Texture: change(static_cast<Sampled *>(nullptr)); break;
            case Kept::Stream: change(static_cast<VertexBuffer *>(nullptr)); break;
            case Kept::Indices: change(static_cast<IndexBuffer *>(nullptr)); break;
            case Kept::Layout: change(static_cast<Declaration *>(nullptr)); break;
            case Kept::Vertex: change(static_cast<VertexShader *>(nullptr)); break;
            case Kept::Pixel: change(static_cast<PixelShader *>(nullptr)); break;
            default: return;
        }
        i.object=next;
    }
    Item &at(Kept kind,WORD a,WORD b) {
        for (auto &i : items) if (i.kind==kind && i.a==a && i.b==b) return i;
        items.push_back({kind,a,b,{},nullptr});
        return items.back();
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DStateBlock9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DStateBlock9 *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT WINAPI Capture() override;
    HRESULT WINAPI Apply() override;
    // Every state, or only those of the pixel or the vertex side.
    void list(D3DSTATEBLOCKTYPE type,const Drawing &now) {
        const bool all=type==D3DSBT_ALL, pixel=all || type==D3DSBT_PIXELSTATE, vertex=all || type==D3DSBT_VERTEXSTATE;
        auto add=[&](Kept kind,DWORD a=0,DWORD b=0) { items.push_back({kind,WORD(a),WORD(b),{},nullptr}); };
        // Among them are the states 10, 40, 47, 153, 164 of Direct3D 8, which stands on this core.
        static constexpr BYTE pixelStates[]={10,40,47,7,8,9,14,15,16,19,20,23,24,25,26,27,36,37,38,52,53,54,55,56,57,58,59,60,
            128,129,130,131,132,133,134,135,168,171,174,175,176,185,186,187,188,189,190,191,192,193,194,195,
            198,199,200,201,202,203,204,205,206,207,208,209};
        static constexpr BYTE vertexStates[]={153,164,9,22,28,29,34,35,36,37,38,48,136,137,139,140,141,142,143,145,146,147,148,151,152,
            154,155,156,157,158,159,160,161,162,163,166,167,170,172,173,178,179,180,181,182,183,184};
        bool chosen[256]={};
        if (pixel) for (auto s : pixelStates) chosen[s]=true;
        if (vertex) for (auto s : vertexStates) chosen[s]=true;
        for (int s=0;s<256;s++) if (chosen[s]) add(Kept::Render,s);
        for (DWORD i=0;i<GPU_STAGES;i++) for (DWORD s=1;s<33;s++) {
            const bool coordinates=s==D3DTSS_TEXCOORDINDEX || s==D3DTSS_TEXTURETRANSFORMFLAGS;
            if (pixel || (vertex && coordinates)) add(Kept::Stage,i,s);
        }
        if (pixel) {
            for (DWORD i=0;i<GPU_SAMPLERS;i++) for (DWORD s=1;s<14;s++) add(Kept::Sampler,i,s);
            add(Kept::Pixel);
            for (DWORD i=0;i<224;i++) add(Kept::Floats,1,i);
            for (DWORD i=0;i<16;i++) add(Kept::Integers,1,i);
            for (DWORD i=0;i<16;i++) add(Kept::Flags,1,i);
        }
        if (vertex) {
            for (DWORD i=GPU_SAMPLERS;i<GPU_ALL_SAMPLERS;i++) for (DWORD s=1;s<14;s++) add(Kept::Sampler,i,s);
            for (auto &l : now.lights) {
                add(Kept::Light,l.index&0xffff,l.index>>16);
                add(Kept::LightOn,l.index&0xffff,l.index>>16);
            }
            for (DWORD i=0;i<GPU_STREAMS;i++) add(Kept::Frequency,i);
            add(Kept::Vertex);
            add(Kept::Layout);
            for (DWORD i=0;i<now.constants[0].rows;i++) add(Kept::Floats,0,i);
            for (DWORD i=0;i<now.constants[0].integerRows;i++) add(Kept::Integers,0,i);
            for (DWORD i=0;i<now.constants[0].integerRows;i++) add(Kept::Flags,0,i);
        }
        if (all) {
            for (DWORD i=0;i<Drawing::TRANSFORMS;i++) add(Kept::Transform,i);
            for (DWORD i=0;i<6;i++) add(Kept::Plane,i);
            for (DWORD i=0;i<GPU_ALL_SAMPLERS;i++) add(Kept::Texture,i);
            for (DWORD i=0;i<GPU_STREAMS;i++) add(Kept::Stream,i);
            for (auto k : {Kept::Indices,Kept::Viewport,Kept::Scissor,Kept::Material}) add(k);
        }
    }
};

// Programs wait for an event query to keep the graphics card from falling behind. Batches
// are already limited to three pictures, so the answer is immediate. An occlusion query counts
// the pixels that pass between its begin and its end. A time stamp is the moment when all work before it was done.
struct Query : Child<Query,Direct3DQuery9Stubs> {
    const D3DQUERYTYPE type;
    uint32_t id=0; // Known to the Metal side from the first begin
    uint64_t value=0, batch=0; // The batch of commands that ends the count
    bool open=false, waiting=false;
    Query(Device *owner,D3DQUERYTYPE t) : Child(owner), type(t) {}
    ~Query();
    bool blocksReset() const { return false; }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DQuery9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DQuery9 *>(this);
        AddRef();
        return S_OK;
    }
    D3DQUERYTYPE WINAPI GetType() override { return type; }
    DWORD WINAPI GetDataSize() override { return type==D3DQUERYTYPE_TIMESTAMP || type==D3DQUERYTYPE_TIMESTAMPFREQ ? 8 : 4; }
    HRESULT WINAPI Issue(DWORD flags) override;
    HRESULT WINAPI GetData(void *out,DWORD size,DWORD flags) override;
};
