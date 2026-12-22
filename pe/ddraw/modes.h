#pragma once

// Shared descriptors for display queries and system-memory surfaces.
static DDPIXELFORMAT pixelFormat(DWORD format) {
    DDPIXELFORMAT p{};
    p.dwSize=sizeof p;
    p.dwFlags=DDPF_RGB;
    p.dwRGBBitCount=pixel_bytes(format)*8;
    if (format==LM_INDEX8) {
        p.dwFlags |= DDPF_PALETTEINDEXED8;
    } else if (format==LM_RGB555 || format==LM_RGB565) {
        p.dwRBitMask=format==LM_RGB565 ? 0xf800 : 0x7c00;
        p.dwGBitMask=format==LM_RGB565 ? 0x07e0 : 0x03e0;
        p.dwBBitMask=0x001f;
    } else {
        p.dwRBitMask=0xff0000;
        p.dwGBitMask=0xff00;
        p.dwBBitMask=0xff;
    }
    return p;
}

struct Mode {
    DWORD width,height,format,hz;
    bool load(DWORD index,bool rates) {
        DEVMODEW dm{};
        dm.dmSize=sizeof dm;
        if (!EnumDisplaySettingsW(nullptr,index,&dm)) return false;
        width=dm.dmPelsWidth;
        height=dm.dmPelsHeight;
        hz=rates ? dm.dmDisplayFrequency : 0;
        switch (dm.dmBitsPerPel) {
            case 8: format=LM_INDEX8; break;
            case 16: format=LM_RGB565; break;
            case 24: format=LM_BGR24; break;
            case 32: format=LM_XRGB32; break;
            default: format=LM_FORMAT_COUNT;
        }
        return true;
    }
    DDSURFACEDESC describe() const {
        DDSURFACEDESC d{};
        d.dwSize=sizeof d;
        d.dwFlags=DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT|DDSD_PITCH|DDSD_REFRESHRATE;
        d.dwWidth=width;
        d.dwHeight=height;
        d.dwRefreshRate=hz;
        d.lPitch=(width*pixel_bytes(format)+3u)&~3u;
        d.ddpfPixelFormat=pixelFormat(format);
        return d;
    }
    bool matches(const DDSURFACEDESC &filter) const {
        DWORD flags=filter.dwFlags;
        return (!(flags&DDSD_WIDTH) || width==filter.dwWidth) &&
               (!(flags&DDSD_HEIGHT) || height==filter.dwHeight) &&
               (!(flags&DDSD_PIXELFORMAT) || pixel_bytes(format)*8==filter.ddpfPixelFormat.dwRGBBitCount) &&
               (!(flags&DDSD_REFRESHRATE) || hz==filter.dwRefreshRate);
    }
    bool operator==(const Mode &m) const {
        return width==m.width && height==m.height && format==m.format && hz==m.hz;
    }
};

static HRESULT enumerateModes(DWORD flags,const DDSURFACEDESC *filter,void *ctx,LPDDENUMMODESCALLBACK cb) {
    if (!cb || (filter && filter->dwSize!=sizeof *filter)) return DDERR_INVALIDPARAMS;
    if (flags & ~(DDEDM_REFRESHRATES|DDEDM_STANDARDVGAMODES)) return DDERR_UNSUPPORTED;
    // Collapse duplicate refresh rates unless explicitly requested. Snapshot the filter
    // because the callback may edit caller-owned memory or enumerate recursively.
    const DDSURFACEDESC request=filter ? *filter : DDSURFACEDESC{};
    size_t count=0,capacity=0;
    std::unique_ptr<Mode[]> seen;
    Mode m{};
    for (DWORD i=0;m.load(i,flags&DDEDM_REFRESHRATES);i++) {
        if (m.format==LM_FORMAT_COUNT || !m.matches(request)) continue;
        if (count && std::find(seen.get(),seen.get()+count,m)!=seen.get()+count) continue;
        if (count==capacity) {
            capacity=capacity ? capacity*2 : 64;
            std::unique_ptr<Mode[]> grown(new(std::nothrow) Mode[capacity]);
            if (!grown) return DDERR_OUTOFMEMORY;
            if (count) std::copy_n(seen.get(),count,grown.get());
            seen.swap(grown);
        }
        seen[count++]=m;
        auto desc=m.describe();
        if (cb(&desc,ctx)==DDENUMRET_CANCEL) break;
    }
    return DD_OK;
}
