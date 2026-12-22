#pragma once

// Formats a picture can have. X formats keep their unused bits and read as opaque.
struct Format {
    D3DFORMAT name;
    uint32_t gpu;
    bool opaque, display;
};
static constexpr Format formats[]={
    {D3DFMT_X8R8G8B8,GPU_BGRX8,true,true},
    {D3DFMT_A8R8G8B8,GPU_BGRA8,false,false},
    {D3DFMT_R5G6B5,GPU_B5G6R5,true,true},
    {D3DFMT_X1R5G5B5,GPU_BGR5X1,true,true},
    {D3DFMT_A1R5G5B5,GPU_BGR5A1,false,false},
    {D3DFMT_A2R10G10B10,GPU_BGR10A2,false,true},
};
static const Format *findFormat(D3DFORMAT name) {
    for (auto &f : formats) if (f.name==name) return &f;
    return nullptr;
}
// The back buffer may add alpha to the display format, but not change its layout.
static bool fitsDisplay(D3DFORMAT display,D3DFORMAT back) {
    if (display==back) return true;
    return (display==D3DFMT_X8R8G8B8 && back==D3DFMT_A8R8G8B8) || (display==D3DFMT_X1R5G5B5 && back==D3DFMT_A1R5G5B5);
}
