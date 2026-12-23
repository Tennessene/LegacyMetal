#pragma once
#include <vector>
#include <unordered_map>
#include "../../bridge/gpu.h"
#include "../../bridge/unix.h"

struct Usage { SRWLOCK lock=SRWLOCK_INIT; std::unordered_map<uint32_t,uint64_t> sizes; uint64_t total=0; };
// Collects commands for the Metal side. As a Wine builtin this DLL has its own Unix library.
// Beside a game it uses the separate builtin legacymetal.dll.
struct Host {
    std::vector<uint8_t> bytes;
    HWND window=nullptr;
    bool verify=false, failed=false, trace=false;
    uint64_t batches=0; // Sent so far
    LONG (WINAPI *call)(void *)=nullptr;
    HMODULE module=nullptr;
    inline static UnixLibrary own;
    inline static LONG sharing=0; // Devices share the Metal side. The last one closes it.
    static LONG WINAPI ownCall(void *batch) { return (*own.dispatch)(own.handle,0,batch); }

    bool open() {
        if (call) return true;
        if (own.handle || findUnixLibrary(&__ImageBase,&own)) call=ownCall;
        else if ((module=LoadLibraryA("legacymetal.dll")))
            call=reinterpret_cast<decltype(call)>(reinterpret_cast<void *>(GetProcAddress(module,"LegacyMetalCall")));
        char value[2];
        verify=GetEnvironmentVariableA("LEGACYMETAL_VERIFY",value,2)==1 && value[0]=='1';
        trace=GetEnvironmentVariableA("LEGACYMETAL_TRACE",value,2)==1 && value[0]=='1';
        if (call) InterlockedIncrement(&sharing);
        return call;
    }
    static uint32_t newId() {
        static LONG serial=0;
        return InterlockedIncrement(&serial);
    }
    // The returned command is only valid until the next one is added.
    template<class T> T *add(uint32_t op,uint32_t extra=0) {
        if (bytes.empty()) bytes.resize(sizeof(GpuBatch));
        if (bytes.size()+sizeof(T)+extra>8u<<20) flush();
        const size_t at=bytes.size();
        bytes.resize(at+sizeof(T)+extra);
        auto made=reinterpret_cast<T *>(bytes.data()+at);
        *reinterpret_cast<GpuHead *>(made)={op,uint32_t(sizeof(T)+extra)};
        return made;
    }
    bool send() {
        auto batch=reinterpret_cast<GpuBatch *>(bytes.data());
        *batch={LM_GPU_VERSION,uint32_t(bytes.size()),uint32_t(uintptr_t(window)),verify};
        const bool ok=open() && !call(batch);
        batches++;
        failed |= !ok;
        return ok;
    }
    bool flush() {
        if (bytes.size()<=sizeof(GpuBatch)) return true;
        const bool ok=send();
        bytes.resize(sizeof(GpuBatch));
        return ok;
    }
    void create(uint32_t id,uint32_t format,uint32_t width,uint32_t height,uint32_t levels=1,uint32_t samples=1) {
        auto c=add<GpuCreate>(GPU_CREATE);
        c->id=id; c->format=format; c->width=width; c->height=height; c->levels=levels; c->kind=GPU_FLAT_TEXTURE; c->depth=1; c->samples=samples;
        charge(id,sizeOf(format,width,height,1,levels)*std::max(samples,1u));
    }
    void destroy(uint32_t id) { charge(id,0); add<GpuDestroy>(GPU_DESTROY)->id=id; }
    // What the resources of this program hold. Games ask how much is left and lower their details by it.
    inline static Usage usage;
    static void charge(uint32_t id,uint64_t size) {
        AcquireSRWLockExclusive(&usage.lock);
        auto found=usage.sizes.find(id);
        if (found!=usage.sizes.end()) { usage.total-=found->second; usage.sizes.erase(found); }
        if (size) { usage.sizes.emplace(id,size); usage.total+=size; }
        ReleaseSRWLockExclusive(&usage.lock);
    }
    // Whole megabytes, starting where Wine does. With 2 GB TrackMania still lowers the detail of its textures.
    static UINT left() {
        AcquireSRWLockShared(&usage.lock);
        const uint64_t limit=0xfff00000u, used=usage.total;
        ReleaseSRWLockShared(&usage.lock);
        return used<limit ? UINT(limit-used) & ~0xfffffu : 0;
    }
    static uint64_t sizeOf(uint32_t format,uint32_t width,uint32_t height,uint32_t depth,uint32_t levels) {
        uint64_t size=0;
        for (uint32_t i=0;i<levels;i++)
            size+=uint64_t(gpu_row(format,std::max(width>>i,1u)))*gpu_rows(format,std::max(height>>i,1u))*std::max(depth>>i,1u);
        return size;
    }
    void write(uint32_t id,uint32_t offset,const BYTE *from,uint32_t size,uint32_t mode) {
        auto w=add<GpuWrite>(GPU_WRITE,(size+3)&~3u);
        w->id=id; w->offset=offset; w->size=size; w->mode=mode;
        memcpy(w+1,from,size);
    }
    void upload(uint32_t id,uint32_t level,uint32_t format,Box box,const BYTE *from,LONG pitch) {
        const uint32_t row=gpu_row(format,box.width), rows=gpu_rows(format,box.height);
        auto p=add<GpuPixels>(GPU_UPLOAD,row*rows);
        p->id=id; p->level=level; p->box=box; p->pitch=row;
        // The last row can end before its padding does.
        const uint32_t used=(gpu_blocks(format) ? (box.width+3)/4 : box.width)*gpu_pixel_bytes(format);
        for (uint32_t y=0;y<rows;y++) memcpy(reinterpret_cast<BYTE *>(p+1)+y*row,from+LONG(y)*pitch,used);
    }
    // Reading waits for everything sent before it.
    bool read(uint32_t id,uint32_t level,uint32_t format,Box box,BYTE *to,LONG pitch) {
        flush();
        const uint32_t row=gpu_row(format,box.width);
        auto p=add<GpuPixels>(GPU_READ,row*box.height);
        p->id=id; p->level=level; p->box=box; p->pitch=row;
        const bool ok=send();
        for (uint32_t y=0;ok && y<box.height;y++)
            memcpy(to+LONG(y)*pitch,reinterpret_cast<BYTE *>(p+1)+y*row,box.width*gpu_pixel_bytes(format));
        bytes.resize(sizeof(GpuBatch));
        return ok;
    }
    bool fetch(uint32_t id,std::vector<BYTE> &out) {
        flush();
        const uint32_t size=out.size();
        auto f=add<GpuFetch>(GPU_FETCH,(size+3)&~3u);
        f->id=id;
        f->size=size;
        const bool ok=send();
        if (ok) memcpy(out.data(),f+1,size);
        bytes.resize(sizeof(GpuBatch));
        return ok;
    }
    // Runs vertices and waits for their outputs, four floats each.
    bool process(const GpuProcess &how,std::vector<float> &out) {
        flush();
        const uint32_t size=how.draw.count*how.outputs*16;
        auto p=add<GpuProcess>(GPU_PROCESS,size);
        const GpuHead head=p->draw.head;
        *p=how;
        p->draw.head=head;
        const bool ok=send();
        out.resize(size/4);
        if (ok) memcpy(out.data(),p+1,size);
        bytes.resize(sizeof(GpuBatch));
        return ok;
    }
    // False when the count is not there yet. Commands that wait to be sent stay together, unless they belong to the count.
    bool counted(uint32_t id,uint64_t batch,uint64_t &value) {
        if (batch==batches && !flush()) return false;
        struct { GpuBatch batch; GpuCounted c; } question{{LM_GPU_VERSION,sizeof question,uint32_t(uintptr_t(window)),verify},{{GPU_COUNTED,sizeof(GpuCounted)},id,0,0,0}};
        const bool ok=open() && !call(&question.batch);
        failed |= !ok;
        value=question.c.pixels|uint64_t(question.c.high)<<32;
        return ok && question.c.ready;
    }
    void close() {
        if (!call) return;
        if (!InterlockedDecrement(&sharing)) add<GpuHead>(GPU_CLOSE);
        flush();
        call=nullptr;
        if (module) FreeLibrary(module);
        module=nullptr;
    }
};
