#pragma once

// Formats a picture can have. X formats keep their unused bits and read as opaque.
struct Format {
    D3DFORMAT name;
    uint32_t gpu;
    bool opaque, display, target; // Usable for the display mode and for drawing into
};
static constexpr Format formats[]={
    {D3DFMT_X8R8G8B8,GPU_BGRX8,true,true,true},
    {D3DFMT_A8R8G8B8,GPU_BGRA8,false,false,true},
    {D3DFMT_R5G6B5,GPU_B5G6R5,true,true,true},
    {D3DFMT_X1R5G5B5,GPU_BGR5X1,true,true,true},
    {D3DFMT_A1R5G5B5,GPU_BGR5A1,false,false,true},
    {D3DFMT_A2R10G10B10,GPU_BGR10A2,false,true,true},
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
// The back buffer may add alpha to the display format, but not change its layout.
static bool fitsDisplay(D3DFORMAT display,D3DFORMAT back) {
    if (display==back) return true;
    return (display==D3DFMT_X8R8G8B8 && back==D3DFMT_A8R8G8B8) || (display==D3DFMT_X1R5G5B5 && back==D3DFMT_A1R5G5B5);
}
