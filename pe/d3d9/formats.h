#pragma once

// Formats a picture can have. X formats keep their unused bits and read as opaque.
struct Format {
    D3DFORMAT name;
    uint32_t gpu;
    bool opaque, display, target, depth=false; // Usable for the display mode, for drawing into and as a depth buffer
    bool raw=false; // A depth texture that gives its values instead of comparing them
    uint32_t stored=0; // How the program sees it, when that differs
    bool locks=false; // A depth buffer that can be locked
    constexpr uint32_t memory() const { return stored ? stored : gpu; }
    constexpr bool gray() const { return stored==GPU_L6V5U5 || stored==GPU_L8V8U8; } // A direction with a brightness, widened on the way
    constexpr bool palette() const { return stored==GPU_P8 || stored==GPU_A8P8 || stored==GPU_A1; } // Converted before a draw
};
static constexpr Format formats[]={
    {D3DFMT_X8R8G8B8,GPU_BGRX8,true,true,true},
    {D3DFMT_A8R8G8B8,GPU_BGRA8,false,false,true},
    {D3DFMT_R5G6B5,GPU_B5G6R5,true,true,true},
    {D3DFMT_X1R5G5B5,GPU_BGR5X1,true,true,true},
    {D3DFMT_A1R5G5B5,GPU_BGR5A1,false,false,true},
    {D3DFMT_A2R10G10B10,GPU_BGR10A2,false,true,true},
    {D3DFMT_A8B8G8R8,GPU_RGBA8,false,false,true},
    {D3DFMT_X8B8G8R8,GPU_RGBX8,true,false,true},
    {D3DFMT_G16R16,GPU_RG16,false,false,true},
    {D3DFMT_A16B16G16R16,GPU_RGBA16,false,false,true},
    {D3DFMT_R16F,GPU_R16F,false,false,true},
    {D3DFMT_G16R16F,GPU_RG16F,false,false,true},
    {D3DFMT_A16B16G16R16F,GPU_RGBA16F,false,false,true},
    {D3DFMT_R32F,GPU_R32F,false,false,true},
    {D3DFMT_G32R32F,GPU_RG32F,false,false,true},
    {D3DFMT_A32B32G32R32F,GPU_RGBA32F,false,false,true},
    // Metal has one precision for all of them, at least as fine as asked for.
    {D3DFMT_D16,GPU_DEPTH,false,false,false,true},
    {D3DFMT_D32,GPU_DEPTH,false,false,false,true},
    {D3DFMT_D24X8,GPU_DEPTH,false,false,false,true},
    {D3DFMT_D24S8,GPU_DEPTH_STENCIL,false,false,false,true},
    {D3DFMT_D24X4S4,GPU_DEPTH_STENCIL,false,false,false,true},
    {D3DFMT_D24FS8,GPU_DEPTH_STENCIL,false,false,false,true},
    {D3DFMT_D16_LOCKABLE,GPU_DEPTH,false,false,false,true,false,GPU_D16,true},
    {D3DFMT_D32F_LOCKABLE,GPU_DEPTH,false,false,false,true,false,0,true},
    {D3DFMT_D32_LOCKABLE,GPU_DEPTH,false,false,false,true,false,GPU_D32,true},
    // Metal has no palettes. A draw gets the colors of the palette that is chosen then.
    {D3DFMT_P8,GPU_BGRA8,false,false,false,false,false,GPU_P8},
    {D3DFMT_A8P8,GPU_BGRA8,false,false,false,false,false,GPU_A8P8},
    {D3DFMT_A1,GPU_BGRA8,false,false,false,false,false,GPU_A1}, // For text, see ComposeRects
    // Names that card makers added, which games ask for by their four letters.
    {D3DFORMAT(MAKEFOURCC('I','N','T','Z')),GPU_DEPTH_STENCIL,false,false,false,true,true},
    {D3DFORMAT(MAKEFOURCC('D','F','2','4')),GPU_DEPTH,false,false,false,true,true},
    {D3DFORMAT(MAKEFOURCC('D','F','1','6')),GPU_DEPTH,false,false,false,true,true},
    // A target without colors, for shadows that only need depth. The colors go nowhere that a program can see.
    {D3DFORMAT(MAKEFOURCC('N','U','L','L')),GPU_BGRA8,false,false,true},
    {D3DFORMAT(MAKEFOURCC('A','T','I','1')),GPU_BC4,false,false,false},
    {D3DFORMAT(MAKEFOURCC('A','T','I','2')),GPU_BC5,false,false,false},
    {D3DFMT_L16,GPU_L16,true,false,false},
    {D3DFMT_V8U8,GPU_RG8S,false,false,false},
    {D3DFMT_Q8W8V8U8,GPU_RGBA8S,false,false,false},
    {D3DFMT_V16U16,GPU_RG16S,false,false,false},
    {D3DFMT_Q16W16V16U16,GPU_RGBA16S,false,false,false},
    {D3DFMT_L6V5U5,GPU_RGBA16S,false,false,false,false,false,GPU_L6V5U5},
    {D3DFMT_X8L8V8U8,GPU_RGBA16S,false,false,false,false,false,GPU_L8V8U8},
    {D3DFMT_A2B10G10R10,GPU_RGB10A2,false,false,false},
    {D3DFMT_A4R4G4B4,GPU_BGRA4,false,false,false},
    {D3DFMT_X4R4G4B4,GPU_BGRX4,true,false,false},
    {D3DFMT_A8,GPU_A8,false,false,false},
    {D3DFMT_L8,GPU_L8,true,false,false},
    {D3DFMT_A8L8,GPU_LA8,false,false,false},
    {D3DFMT_DXT1,GPU_BC1,false,false,false},
    {D3DFMT_DXT2,GPU_BC2,false,false,false},
    {D3DFMT_DXT3,GPU_BC2,false,false,false},
    {D3DFMT_DXT4,GPU_BC3,false,false,false},
    {D3DFMT_DXT5,GPU_BC3,false,false,false},
};
static const Format *findFormat(D3DFORMAT name) {
    for (auto &f : formats) if (f.name==name) return &f;
    return nullptr;
}
// Formats that Metal has no use for. Programs can still keep pictures of them in memory.
static constexpr Format plainFormats[]={
    {D3DFMT_R8G8B8,GPU_BGRA8,true,false,false,false,false,GPU_PLAIN+3},
    {D3DFMT_R3G3B2,GPU_BGRA8,true,false,false,false,false,GPU_PLAIN+1},
    {D3DFMT_A8R3G3B2,GPU_BGRA8,false,false,false,false,false,GPU_PLAIN+2},
    {D3DFMT_A4L4,GPU_BGRA8,false,false,false,false,false,GPU_PLAIN+1},
    {D3DFMT_UYVY,GPU_BGRA8,true,false,false,false,false,GPU_PLAIN+2},
    {D3DFMT_YUY2,GPU_BGRA8,true,false,false,false,false,GPU_PLAIN+2},
    {D3DFORMAT(65),GPU_BGRA8,true,false,false,false,false,GPU_PLAIN+4}, // W11V11U10 of Direct3D 8
    {D3DFMT_A2W10V10U10,GPU_BGRA8,false,false,false,false,false,GPU_PLAIN+4},
};
static const Format *memoryFormat(D3DFORMAT name) {
    for (auto &f : plainFormats) if (f.name==name) return &f;
    return findFormat(name);
}
// Puts pixels into a texture and changes the few layouts that Metal does not have.
static void uploadPixels(Host &host,uint32_t id,uint32_t level,const Format *f,Box box,const BYTE *from,LONG pitch) {
    if (!f->gray()) return host.upload(id,level,f->gpu,box,from,pitch);
    std::vector<SHORT> wide(size_t(box.width)*box.height*4);
    const auto full=[](int v,int most) { return SHORT(std::max(v,-most)*32767/most); };
    for (uint32_t y=0;y<box.height;y++) for (uint32_t x=0;x<box.width;x++) {
        const BYTE *p=from+LONG(y)*pitch+x*gpu_pixel_bytes(f->stored);
        SHORT *to=&wide[(size_t(y)*box.width+x)*4];
        if (f->stored==GPU_L6V5U5) {
            const int v=p[0]|p[1]<<8;
            to[0]=full((v&31)-(v&16)*2,15);
            to[1]=full((v>>5&31)-(v>>5&16)*2,15);
            to[2]=full(v>>10&63,63);
        } else {
            to[0]=full(int8_t(p[0]),127);
            to[1]=full(int8_t(p[1]),127);
            to[2]=full(p[2],255);
        }
        to[3]=32767;
    }
    host.upload(id,level,f->gpu,box,reinterpret_cast<BYTE *>(wide.data()),box.width*8);
}
static bool backFormat(const Format *f) { return f && f->gpu<=GPU_BGR10A2; }
// The back buffer may add alpha to the display format, but not change its layout.
static bool fitsDisplay(D3DFORMAT display,D3DFORMAT back) {
    if (display==back) return true;
    return (display==D3DFMT_X8R8G8B8 && back==D3DFMT_A8R8G8B8) || (display==D3DFMT_X1R5G5B5 && back==D3DFMT_A1R5G5B5);
}
