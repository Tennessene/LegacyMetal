#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL caps %d %s\n",__LINE__,#e); return 0; } } while (0)

int test_caps(IDirectDraw *dd,int project) {
    DDCAPS driver={.dwSize=sizeof driver},software={.dwSize=sizeof software};
    CHECK(IDirectDraw_GetCaps(dd,NULL,NULL)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDraw_GetCaps(dd,&driver,&software)==DD_OK);
    CHECK(driver.dwSize==sizeof driver && software.dwSize==sizeof software);
    CHECK(driver.dwCaps&DDCAPS_BLT);
    CHECK(IDirectDraw_GetCaps(dd,NULL,&software)==DD_OK);
    const DWORD sizes[]={sizeof(DDCAPS_DX3),sizeof(DDCAPS_DX5),sizeof(DDCAPS_DX6),sizeof(DDCAPS_DX7)};
    for (unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++) {
        struct { DDCAPS data; BYTE tail[16]; } block;
        memset(&block,0xa5,sizeof block);
        block.data.dwSize=sizes[i];
        CHECK(IDirectDraw_GetCaps(dd,&block.data,NULL)==DD_OK);
        CHECK(block.data.dwSize==sizes[i] && block.data.dwCaps==driver.dwCaps);
        for (size_t j=sizes[i];j<sizeof block;j++) CHECK(((BYTE *)&block)[j]==0xa5);
    }
    DWORD n=0;
    CHECK(IDirectDraw_GetFourCCCodes(dd,&n,NULL)==DD_OK);
    CHECK(n==driver.dwNumFourCCCodes);
    CHECK(IDirectDraw_Initialize(dd,NULL)==DDERR_ALREADYINITIALIZED);
    if (project) {
        DWORD blits=DDCAPS_BLT|DDCAPS_BLTSTRETCH|DDCAPS_BLTCOLORFILL|DDCAPS_COLORKEY|DDCAPS_CANBLTSYSMEM;
        DWORD keys=DDCKEYCAPS_SRCBLT|DDCKEYCAPS_DESTBLT;
        CHECK((driver.dwCaps&blits)==blits && (driver.dwCKeyCaps&keys)==keys);
        CHECK((driver.dwPalCaps&DDPCAPS_8BIT) && (driver.dwCaps2&DDCAPS2_CANRENDERWINDOWED));
        CHECK(driver.ddsOldCaps.dwCaps==driver.ddsCaps.dwCaps);
        CHECK(driver.ddsCaps.dwCaps&DDSCAPS_OFFSCREENPLAIN);
        CHECK((driver.dwCaps&DDCAPS_3D) && !(driver.dwCaps&(DDCAPS_OVERLAY|DDCAPS_BLTFOURCC)));
        CHECK((driver.ddsCaps.dwCaps&DDSCAPS_TEXTURE) && !(driver.ddsCaps.dwCaps&DDSCAPS_OVERLAY));
        // The compressed textures, and nothing for video
        DWORD codes[6]={0}, room=6;
        CHECK(n==5 && IDirectDraw_GetFourCCCodes(dd,&room,codes)==DD_OK && room==5 && !codes[5]);
        for (int i=0;i<5;i++) CHECK(codes[i]==MAKEFOURCC('D','X','T','1'+i));
        room=1;
        codes[1]=0;
        CHECK(IDirectDraw_GetFourCCCodes(dd,&room,codes)==DD_OK && room==5 && !codes[1]);
        CHECK(driver.dwVidMemTotal && driver.dwVidMemFree<=driver.dwVidMemTotal);
        CHECK(IDirectDraw_GetFourCCCodes(dd,NULL,NULL)==DDERR_INVALIDPARAMS);
        software.dwSize=sizeof software-1;
        CHECK(IDirectDraw_GetCaps(dd,&driver,&software)==DDERR_INVALIDPARAMS);
    }
    DDSURFACEDESC desc={.dwSize=sizeof desc,.dwFlags=DDSD_CAPS|DDSD_HEIGHT|DDSD_WIDTH,.dwWidth=9,.dwHeight=3};
    desc.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *s=NULL;
    CHECK(IDirectDraw_CreateSurface(dd,&desc,&s,NULL)==DD_OK);
    CHECK(IDirectDrawSurface_Initialize(s,dd,&desc)==DDERR_ALREADYINITIALIZED);
    CHECK(IDirectDrawSurface_GetBltStatus(s,0)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_GetBltStatus(s,DDGBS_CANBLT)==DD_OK);
    CHECK(IDirectDrawSurface_GetBltStatus(s,DDGBS_ISBLTDONE)==DD_OK);
    CHECK(IDirectDrawSurface_IsLost(s)==DD_OK && IDirectDrawSurface_Restore(s)==DD_OK);
    IDirectDrawSurface_Release(s);
    puts("PASS DirectDraw caps, legacy sizes, FourCC count and system memory status");
    return 1;
}
