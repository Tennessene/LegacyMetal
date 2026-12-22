#pragma once
#include <vector>
#include "../../bridge/gpu.h"
#include "../../bridge/unix.h"

// Collects commands for the Metal side. As a Wine builtin this DLL has its own Unix library.
// Beside a game it uses the separate builtin legacymetal.dll.
struct Host {
    std::vector<uint8_t> bytes;
    HWND window=nullptr;
    bool verify=false, failed=false;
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
        failed |= !ok;
        return ok;
    }
    bool flush() {
        if (bytes.size()<=sizeof(GpuBatch)) return true;
        const bool ok=send();
        bytes.resize(sizeof(GpuBatch));
        return ok;
    }
    void create(uint32_t id,uint32_t format,uint32_t width,uint32_t height) {
        auto c=add<GpuCreate>(GPU_CREATE);
        c->id=id; c->format=format; c->width=width; c->height=height;
    }
    void destroy(uint32_t id) { add<GpuDestroy>(GPU_DESTROY)->id=id; }
    static uint32_t rowBytes(uint32_t format,uint32_t width) { return (width*gpu_pixel_bytes(format)+3)&~3u; }
    void upload(uint32_t id,uint32_t format,Box box,const BYTE *from,LONG pitch) {
        const uint32_t row=rowBytes(format,box.width);
        auto p=add<GpuPixels>(GPU_UPLOAD,row*box.height);
        p->id=id; p->box=box; p->pitch=row;
        for (uint32_t y=0;y<box.height;y++)
            memcpy(reinterpret_cast<BYTE *>(p+1)+y*row,from+LONG(y)*pitch,box.width*gpu_pixel_bytes(format));
    }
    // Reading waits for everything sent before it.
    bool read(uint32_t id,uint32_t format,Box box,BYTE *to,LONG pitch) {
        flush();
        const uint32_t row=rowBytes(format,box.width);
        auto p=add<GpuPixels>(GPU_READ,row*box.height);
        p->id=id; p->box=box; p->pitch=row;
        const bool ok=send();
        for (uint32_t y=0;ok && y<box.height;y++)
            memcpy(to+LONG(y)*pitch,reinterpret_cast<BYTE *>(p+1)+y*row,box.width*gpu_pixel_bytes(format));
        bytes.resize(sizeof(GpuBatch));
        return ok;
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
