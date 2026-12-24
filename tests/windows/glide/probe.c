// Glide 2 of the project's glide2x.dll. Wine has none, so nothing can be compared. Expected values are calculated here
// from the published rules of the chips.
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int hidden, part; // Part 0 is everything, 1 all but the units, 2 and 3 one half of the units each
static volatile LONG beats;
static HWND win;
enum { W=640, H=480 };
typedef struct { float sow, tow, oow; } Tmu;
typedef struct { float x, y, z, r, g, b, ooz, a, oow; Tmu tmu[2]; } V;
typedef struct { int small, large, aspect, format; void *data; } Info;
typedef struct { int size; void *bits; DWORD stride; int mode, origin; } Lfb;
typedef struct { BYTE y[16]; SHORT i[4][3], q[4][3]; DWORD packed[12]; } Ncc;
typedef struct { DWORD width, height; int small, large, aspect, format; union { Ncc ncc; DWORD palette[256]; } table; void *data; DWORD size; } File;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d %s\n",__LINE__,#x); return 0; } } while (0)

// Every function by the name that programs look for
#define LIST \
    F(void,grGlideInit,0,(void)) F(void,grGlideShutdown,0,(void)) F(void,grGlideGetVersion,4,(char *)) F(void,grGlideGetState,4,(void *)) \
    F(void,grGlideSetState,4,(const void *)) F(int,grSstQueryBoards,4,(int *)) F(int,grSstQueryHardware,4,(int *)) F(void,grSstSelect,4,(int)) \
    F(int,grSstWinOpen,28,(DWORD,int,int,int,int,int,int)) F(void,grSstWinClose,0,(void)) F(DWORD,grSstScreenWidth,0,(void)) F(DWORD,grSstScreenHeight,0,(void)) \
    F(void,grSstIdle,0,(void)) F(void,grSstOrigin,4,(int)) F(void,grHints,8,(DWORD,DWORD)) F(void,grBufferClear,12,(DWORD,int,int)) F(void,grBufferSwap,4,(int)) \
    F(int,grBufferNumPending,0,(void)) F(void,grRenderBuffer,4,(int)) F(void,grClipWindow,16,(DWORD,DWORD,DWORD,DWORD)) F(void,grCullMode,4,(int)) \
    F(void,grDrawTriangle,12,(const V *,const V *,const V *)) F(void,grDrawPolygonVertexList,8,(int,const V *)) F(void,grDrawPlanarPolygonVertexList,8,(int,const V *)) \
    F(void,grDrawPolygon,12,(int,const int *,const V *)) F(void,grDrawLine,8,(const V *,const V *)) F(void,grDrawPoint,4,(const V *)) \
    F(void,grAlphaBlendFunction,16,(int,int,int,int)) F(void,grColorCombine,20,(int,int,int,int,int)) F(void,grAlphaCombine,20,(int,int,int,int,int)) \
    F(void,guColorCombineFunction,4,(int)) F(void,guAlphaSource,4,(int)) F(void,grAlphaControlsITRGBLighting,4,(int)) F(void,grAlphaTestFunction,4,(int)) \
    F(void,grAlphaTestReferenceValue,4,(int)) F(void,grChromakeyMode,4,(int)) F(void,grChromakeyValue,4,(DWORD)) F(void,grColorMask,8,(int,int)) \
    F(void,grConstantColorValue,4,(DWORD)) F(void,grDepthBiasLevel,4,(int)) F(void,grDepthBufferFunction,4,(int)) F(void,grDepthBufferMode,4,(int)) \
    F(void,grDepthMask,4,(int)) F(void,grFogColorValue,4,(DWORD)) F(void,grFogMode,4,(int)) F(void,grFogTable,4,(const BYTE *)) F(float,guFogTableIndexToW,4,(int)) \
    F(void,guFogGenerateExp,8,(BYTE *,float)) F(void,guFogGenerateLinear,12,(BYTE *,float,float)) F(DWORD,grTexMinAddress,4,(int)) F(DWORD,grTexMaxAddress,4,(int)) \
    F(DWORD,grTexCalcMemRequired,16,(int,int,int,int)) F(DWORD,grTexTextureMemRequired,8,(DWORD,Info *)) F(void,grTexSource,16,(int,DWORD,DWORD,Info *)) \
    F(void,grTexClampMode,12,(int,int,int)) F(void,grTexFilterMode,12,(int,int,int)) F(void,grTexMipMapMode,12,(int,int,int)) F(void,grTexLodBiasValue,8,(int,float)) \
    F(void,grTexNCCTable,8,(int,DWORD)) F(void,grTexCombine,28,(int,int,int,int,int,int,int)) F(void,guTexCombineFunction,8,(int,int)) \
    F(void,grTexDetailControl,16,(int,int,int,float)) F(void,grTexDownloadMipMap,16,(int,DWORD,DWORD,Info *)) \
    F(void,grTexDownloadMipMapLevel,32,(int,DWORD,int,int,int,int,DWORD,void *)) \
    F(void,grTexDownloadMipMapLevelPartial,40,(int,DWORD,int,int,int,int,DWORD,void *,int,int)) F(void,grTexDownloadTable,12,(int,DWORD,void *)) \
    F(int,grLfbLock,24,(int,int,int,int,int,Lfb *)) F(int,grLfbUnlock,8,(int,int)) F(int,grLfbReadRegion,28,(int,DWORD,DWORD,DWORD,DWORD,DWORD,void *)) \
    F(int,grLfbWriteRegion,32,(int,DWORD,DWORD,int,DWORD,DWORD,int,void *)) F(void,grGammaCorrectionValue,4,(float)) F(void,grLfbConstantAlpha,4,(int)) F(void,grLfbConstantDepth,4,(int)) F(void,grDitherMode,4,(int)) \
    F(DWORD,guTexAllocateMemory,60,(int,int,int,int,int,int,int,int,int,int,int,int,int,float,int)) F(void,guTexDownloadMipMap,12,(DWORD,const void *,const Ncc *)) \
    F(void,guTexSource,4,(DWORD)) F(void,guTexMemReset,0,(void)) F(DWORD,guTexMemQueryAvail,4,(int)) F(void,grDisableAllEffects,0,(void)) \
    F(void,grAADrawTriangle,24,(const V *,const V *,const V *,int,int,int)) F(void,grAADrawPolygonVertexList,8,(int,const V *)) F(void,grAADrawLine,8,(const V *,const V *)) \
    F(void,grAADrawPoint,4,(const V *)) F(int,guEncodeRLE16,16,(void *,void *,DWORD,DWORD)) F(void,grLfbWriteColorSwizzle,8,(int,int)) \
    F(int,gu3dfGetInfo,8,(const char *,File *)) F(int,gu3dfLoad,8,(const char *,File *))
#define F(result,name,size,args) static result (__stdcall *name) args;
LIST
#undef F
static int load(void) {
    HMODULE m=LoadLibraryA("glide2x.dll");
    CHECK(m);
#define F(result,name,size,args) *(FARPROC *)&name=GetProcAddress(m,"_" #name "@" #size); if (!name) { puts("FAIL no " #name); return 0; }
    LIST
#undef F
    return 1;
}

static DWORD wide16(WORD v) { DWORD r=v>>11, g=v>>5&63, b=v&31; return (r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2); }
static DWORD at(int x,int y) {
    InterlockedIncrement(&beats);
    WORD v=0xdead;
    if (!grLfbReadRegion(1,x,y,1,1,2,&v)) puts("FAIL reading a pixel");
    return wide16(v);
}
static int near_(DWORD a,DWORD b,int limit) {
    for (int i=0;i<24;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>limit) return 0;
    return 1;
}
static int shows(int line,const char *what,int x,int y,DWORD wanted,int limit) {
    const DWORD got=at(x,y);
    if (near_(got,wanted&0xffffff,limit)) return 1;
    printf("FAIL line %d %s at %d,%d is %06lx not %06lx\n",line,what,x,y,got,wanted&0xffffff);
    return 0;
}
// A step of 5 bits is 8
#define SHOWS(what,x,y,c) CHECK(shows(__LINE__,what,x,y,c,9))
#define CLOSE(what,x,y,c,l) CHECK(shows(__LINE__,what,x,y,c,l))

static V corner(float x,float y,float w,float s,float t,DWORD c) {
    V v;
    memset(&v,0,sizeof v);
    v.x=x; v.y=y; v.oow=1/w; v.ooz=65535/w;
    v.r=(float)(c>>16&255); v.g=(float)(c>>8&255); v.b=(float)(c&255); v.a=(float)(c>>24);
    for (int i=0;i<2;i++) v.tmu[i]=(Tmu){s/w,t/w,1/w};
    return v;
}
static void quad4(float l,float t,float r,float b,float w,float s,float u,DWORD c) {
    V v[4]={corner(l,t,w,0,0,c),corner(r,t,w,s,0,c),corner(r,b,w,s,u,c),corner(l,b,w,0,u,c)};
    grDrawPolygonVertexList(4,v);
}
static void quad(float l,float t,float r,float b,DWORD c) { quad4(l,t,r,b,1,256,256,c); }
static void plain(void) { // Colors of the vertices
    grColorCombine(1,0,0,2,0);
    grAlphaCombine(1,0,0,2,0);
    grAlphaBlendFunction(4,0,4,0);
    grChromakeyMode(0);
    grFogMode(0);
    grAlphaTestFunction(7);
    grDepthBufferMode(0);
    grDepthMask(0);
    grDepthBiasLevel(0);
    grColorMask(1,0);
    grCullMode(0);
    grHints(0,0);
    for (int i=0;i<2;i++) {
        guTexCombineFunction(i,1);
        grTexFilterMode(i,0,0);
        grTexClampMode(i,0,0);
        grTexMipMapMode(i,0,0);
        grTexLodBiasValue(i,0);
    }
}
static void textured(void) { grColorCombine(3,8,1,1,0); grAlphaCombine(3,8,1,1,0); }
// One color as a texture of 1555 or 4444 with 8 by 8 pixels
static void solid(int n,DWORD address,DWORD c) {
    WORD t[64];
    for (int i=0;i<64;i++) t[i]=(WORD)((c>>28)<<12|(c>>20&15)<<8|(c>>12&15)<<4|(c>>4&15));
    Info info={5,5,3,12,t};
    grTexDownloadMipMap(n,address,3,&info);
    grTexSource(n,address,3,&info);
}

static int basics(void) {
    int hw[64];
    char name[80];
    CHECK(grSstQueryBoards(hw) && hw[0]==1);
    CHECK(grSstQueryHardware(hw) && hw[0]==1 && hw[4]==2);
    grGlideGetVersion(name);
    CHECK(!strncmp(name,"Glide Version 2.",16));
    CHECK(grSstScreenWidth()==W && grSstScreenHeight()==H);
    CHECK(!grBufferNumPending());
    CHECK(fabsf(guFogTableIndexToW(0)-1)<1e-4f && fabsf(guFogTableIndexToW(1)-8/7.f)<1e-4f && fabsf(guFogTableIndexToW(4)-2)<1e-4f && fabsf(guFogTableIndexToW(63)-52428.8f)<1);
    CHECK(grTexCalcMemRequired(0,0,3,5)==65536 && grTexCalcMemRequired(8,0,3,10)==174768 && grTexCalcMemRequired(1,0,0,5)==8192+2048);
    CHECK(grTexCalcMemRequired(8,8,3,5)==8);
    Info t={8,0,3,5,NULL};
    CHECK(grTexTextureMemRequired(1,&t)==(65536+4096+256+16+1+7)/8*8);
    CHECK(grTexMaxAddress(0)-grTexMinAddress(0)>2000000);
    puts("PASS answers");
    return 1;
}
static int shapes(void) {
    plain();
    grBufferClear(0x204060,0,0);
    SHOWS("clear",0,0,0x204060);
    SHOWS("clear",W-1,H-1,0x204060);
    // The edge pixels of a square, with its top at 10
    quad(10,10,20,20,0xffff0000);
    SHOWS("square",10,10,0xff0000); SHOWS("square",19,19,0xff0000);
    SHOWS("square",9,10,0x204060); SHOWS("square",20,19,0x204060); SHOWS("square",10,9,0x204060); SHOWS("square",19,20,0x204060);
    // Positions with the large number that rounds them
    quad(786432+30,786432+10,786432+40,786432+20,0xff00ff00);
    SHOWS("rounded",30,10,0x00ff00); SHOWS("rounded",39,19,0x00ff00); SHOWS("rounded",29,10,0x204060); SHOWS("rounded",40,10,0x204060);
    grClipWindow(100,100,120,120);
    quad(90,90,130,130,0xff0000ff);
    grBufferClear(0xffffff,0,0);
    grClipWindow(0,0,W,H);
    SHOWS("clip window",100,100,0xffffff); SHOWS("clip window",119,119,0xffffff); SHOWS("clip window",99,100,0x204060); SHOWS("clip window",120,110,0x204060);
    // Colors run straight over the screen, whatever w says.
    V v[4]={corner(200,100,1,0,0,0xff000000),corner(328,100,16,0,0,0xffff80ff),corner(328,110,16,0,0,0xffff80ff),corner(200,110,1,0,0,0xff000000)};
    grDrawPlanarPolygonVertexList(4,v);
    CLOSE("straight color",264,105,0x804080,12);
    // Pictures seen from behind. The first square goes one way around, the second the other.
    V a=corner(10,200,1,0,0,~0u), b=corner(30,200,1,0,0,~0u), c=corner(10,220,1,0,0,~0u);
    const float area=(a.x-b.x)*(b.y-c.y)-(b.x-c.x)*(a.y-b.y);
    grCullMode(area<0 ? 1 : 2);
    grDrawTriangle(&a,&b,&c);
    SHOWS("culled",12,205,0x204060);
    grDrawTriangle(&a,&c,&b);
    SHOWS("not culled",12,205,0xffffff);
    grCullMode(0);
    a=corner(50.5f,200.5f,1,0,0,0xffffff00); b=corner(80.5f,200.5f,1,0,0,0xffffff00);
    grDrawLine(&a,&b);
    SHOWS("line",65,200,0xffff00);
    a=corner(90.5f,200.5f,1,0,0,0xffff00ff);
    grDrawPoint(&a);
    SHOWS("point",90,200,0xff00ff); SHOWS("point",91,200,0x204060);
    int order[]={2,1,0,3};
    V p[4]={corner(120,220,1,0,0,0xff00ffff),corner(120,200,1,0,0,0xff00ffff),corner(100,200,1,0,0,0xff00ffff),corner(100,220,1,0,0,0xff00ffff)};
    grDrawPolygon(4,order,p);
    SHOWS("numbered corners",101,218,0x00ffff); SHOWS("numbered corners",118,201,0x00ffff);
    // The other origin
    grSstOrigin(1);
    quad(300,10,310,20,0xffff0000);
    grClipWindow(0,0,W,1);
    grBufferClear(0x00ff00,0,0);
    grClipWindow(0,0,W,H);
    grSstOrigin(0);
    SHOWS("lower origin",300,H-11,0xff0000); SHOWS("lower origin",300,H-20,0xff0000); SHOWS("lower origin",300,H-10,0x204060);
    SHOWS("lower origin",5,H-1,0x00ff00); SHOWS("lower origin",5,H-2,0x204060);
    puts("PASS shapes and clears");
    return 1;
}

// The rules again, in numbers from 0 to 1
static float unit(int function,int factor,float local,float localAlpha,float other,const float *by,int invert) {
    float f=by[factor&7];
    if (factor&8) f=1-f;
    float v=0;
    switch (function) {
        case 1: v=local; break;
        case 2: v=localAlpha; break;
        case 3: v=f*other; break;
        case 4: v=f*other+local; break;
        case 5: v=f*other+localAlpha; break;
        case 6: v=f*(other-local); break;
        case 7: v=f*(other-local)+local; break;
        case 8: v=f*(other-local)+localAlpha; break;
        case 9: v=f*-local+local; break;
        case 16: v=f*-local+localAlpha; break;
    }
    v=v<0 ? 0 : v>1 ? 1 : v;
    return invert ? 1-v : v;
}
static void parts(DWORD c,float *to) { for (int i=0;i<4;i++) to[i]=(float)(c>>(i==3 ? 24 : 16-i*8)&255)/255; }
static DWORD whole(const float *c) { return (DWORD)(c[0]*255+0.5f)<<16|(DWORD)(c[1]*255+0.5f)<<8|(DWORD)(c[2]*255+0.5f); }
static const int functions[]={0,1,2,3,4,5,6,7,8,9,16}, factors[]={0,1,2,3,4,5,8,9,10,11,12,13};
static int combiners(void) {
    const DWORD I=0x9950a0f0, C=0x4d20c060, T=0xcc4488ee;
    float it[4], ct[4], tx[4];
    parts(I,it); parts(C,ct); parts(T,tx);
    plain();
    grConstantColorValue(C);
    solid(0,0,T);
    int count=0;
    for (int f=0;f<11;f++) for (int k=0;k<12;k++) for (int way=0;way<6;way++) {
        if (part && way%2!=part-2) continue;
        const int local=way&1, other=way/2, invert=(f+k+way)%5==0;
        const float *l=local ? ct : it, *o=other==0 ? it : other==1 ? tx : ct;
        grBufferClear(0,0,0);
        // Color with every choice, alpha with the same numbers and shown as gray through blending
        grColorCombine(functions[f],factors[k],local,other,invert);
        grAlphaCombine(1,0,local,other,0);
        quad(10,10,20,20,I);
        float want[4];
        for (int i=0;i<3;i++) {
            const float by[]={0,l[i],o[3],l[3],tx[3],tx[i],0,0};
            want[i]=unit(functions[f],factors[k],l[i],l[3],o[i],by,invert);
        }
        if (!shows(__LINE__,"color unit",15,15,whole(want),10)) { printf("function %d factor %d local %d other %d invert %d\n",functions[f],factors[k],local,other,invert); return 0; }
        grColorCombine(0,0,1,2,1); // White
        grAlphaCombine(functions[f],factors[k],local,other,invert);
        grAlphaBlendFunction(1,0,4,0);
        quad(30,10,40,20,I);
        grAlphaBlendFunction(4,0,4,0);
        const float by[]={0,l[3],o[3],l[3],tx[3],tx[3],0,0};
        want[0]=want[1]=want[2]=unit(functions[f],factors[k],l[3],l[3],o[3],by,invert);
        if (!shows(__LINE__,"alpha unit",35,15,whole(want),10)) { printf("function %d factor %d local %d other %d invert %d\n",functions[f],factors[k],local,other,invert); return 0; }
        count++;
    }
    printf("PASS combine units in %d ways\n",count);

    if (part==3) return 1;
    // The units of the two texture chips. The first is fed by the second.
    const DWORD S=0x66ee7733;
    float up[4];
    parts(S,up);
    solid(1,4096,S);
    count=0;
    for (int f=0;f<11;f++) for (int k=0;k<12;k++) {
        if ((factors[k]&7)==4 || (factors[k]&7)==5) continue; // These depend on the size
        const int invert=(f+k)%3==0;
        plain();
        grTexCombine(0,functions[f],factors[k],1,0,invert,0);
        textured();
        grBufferClear(0,0,0);
        quad(10,10,20,20,~0u);
        float want[4];
        for (int i=0;i<3;i++) {
            const float by[]={0,tx[i],up[3],tx[3],0,0,0,0};
            want[i]=unit(functions[f],factors[k],tx[i],tx[3],up[i],by,invert);
        }
        if (!shows(__LINE__,"texture unit",15,15,whole(want),10)) { printf("function %d factor %d invert %d\n",functions[f],factors[k],invert); return 0; }
        count++;
    }
    printf("PASS two texture chips in %d ways\n",count);
    // Ready-made functions
    plain();
    guColorCombineFunction(6); // Texture times color
    grBufferClear(0,0,0);
    quad(10,10,20,20,0xff80ff40);
    SHOWS("texture times color",15,15,0x22883c);
    guTexCombineFunction(0,4); // Both textures multiplied
    guColorCombineFunction(4);
    quad(30,10,40,20,~0u);
    SHOWS("two textures",35,15,0x403f30);
    // Alpha of the texture chooses between the constant and the vertex.
    plain();
    grConstantColorValue(0x00ff00);
    grAlphaControlsITRGBLighting(1);
    quad(50,10,60,20,0xffff0000);
    solid(0,0,0x20ffffff);
    quad(70,10,80,20,0xffff0000);
    grAlphaControlsITRGBLighting(0);
    SHOWS("lit by the constant",55,15,0x00ff00); SHOWS("lit by the vertex",75,15,0xff0000);
    puts("PASS ready-made functions");
    return 1;
}
static int pixels(void) {
    static const int sources[]={0,1,2,3,4,5,6,7,15};
    const DWORD S=0x66c08040, D=0x305090;
    float s[4], d[4];
    parts(S,s); parts(D|0xff000000,d);
    plain();
    for (int i=0;i<9;i++) for (int j=0;j<8;j++) {
        float want[3];
        grBufferClear(D,0,0);
        grAlphaBlendFunction(sources[i],sources[j],4,0);
        quad(10,10,20,20,S);
        for (int n=0;n<3;n++) {
            const float a=s[3], from[]={0,a,d[n],1,1,1-a,1-d[n],0,0}, to[]={0,a,s[n],1,1,1-a,1-s[n],0};
            const float v=s[n]*from[i]+d[n]*to[j];
            want[n]=v>1 ? 1 : v;
        }
        if (!shows(__LINE__,"blend",15,15,whole(want),10)) { printf("source %d target %d\n",sources[i],sources[j]); return 0; }
    }
    // Alpha plane of the target
    plain();
    grColorMask(1,1);
    grBufferClear(0,0x40,0);
    grAlphaBlendFunction(3,0,4,0);
    quad(10,10,20,20,0xffffffff);
    quad(10,10,15,20,0xff808080);
    SHOWS("stored alpha",17,15,0x404040); SHOWS("new alpha",12,15,0x808080);
    puts("PASS blending");
    plain();
    grBufferClear(0,0,0);
    for (int f=0;f<8;f++) for (int n=0;n<3;n++) {
        grAlphaTestFunction(f);
        grAlphaTestReferenceValue(100);
        quad((float)(10+f*20),(float)(10+n*20),(float)(20+f*20),(float)(20+n*20),(DWORD)(99+n)<<24|0xffffff);
        const int pass=n==0 ? f&1 : n==1 ? f>>1&1 : f>>2&1;
        SHOWS("alpha test",15+f*20,15+n*20,pass ? 0xffffff : 0);
    }
    plain();
    grColorMask(0,0);
    quad(10,100,20,110,~0u);
    SHOWS("color mask",15,105,0);
    puts("PASS alpha test and mask");
    // The key is compared before the unit changes the color.
    plain();
    solid(0,0,0xffff00ff);
    guColorCombineFunction(6);
    grChromakeyValue(0xff00ff);
    grChromakeyMode(1);
    grBufferClear(0x102030,0,0);
    quad(10,10,20,20,0xff808080);
    SHOWS("keyed",15,15,0x102030);
    grChromakeyValue(0xff10ff);
    quad(10,10,20,20,0xff808080);
    SHOWS("not the key",15,15,0x800080);
    puts("PASS chroma key");
    return 1;
}
static int depth(void) {
    for (int mode=1;mode<=2;mode++) {
        // Distances 2, 3 and 4. A larger number is nearer in a Z-buffer of Glide and further in a W-buffer.
        for (int f=0;f<8;f++) for (int n=0;n<3;n++) {
            plain();
            grDepthBufferMode(mode);
            grDepthMask(1);
            grDepthBufferFunction(7);
            grBufferClear(0,0,mode==1 ? 0 : 0xffff);
            quad4(10,10,20,20,3,0,0,0xff0000ff);
            grDepthBufferFunction(f);
            quad4(10,10,20,20,(float)(2+n),0,0,0xffff0000);
            const int order=mode==1 ? 2-n : n; // Of the new depth against the old one: less, equal, greater
            SHOWS(mode==1 ? "Z-buffer" : "W-buffer",15,15,f>>order&1 ? 0xff0000 : 0x0000ff);
        }
        // Cleared to a depth in between. 0x1800 is 3 as a small float.
        plain();
        grDepthBufferMode(mode);
        grDepthMask(1);
        grDepthBufferFunction(mode==1 ? 4 : 1);
        grBufferClear(0,0,mode==1 ? 65535/3 : 0x1800);
        quad4(10,10,20,20,2.9f,0,0,0xffff0000);
        quad4(30,10,40,20,3.1f,0,0,0xffff0000);
        SHOWS("before the cleared depth",15,15,0xff0000); SHOWS("behind it",35,15,0);
        // The bias counts in steps of the buffer.
        grDepthMask(0);
        const int step=mode==1 ? 800 : -200;
        grDepthBiasLevel(step);
        quad4(50,10,60,20,3.1f,0,0,0xffff0000);
        grDepthBiasLevel(-step);
        quad4(70,10,80,20,2.95f,0,0,0xffff0000);
        SHOWS("pulled forward",55,15,0xff0000); SHOWS("pushed back",75,15,0);
        grDepthBiasLevel(0);
        // Numbers read from the buffer
        WORD v=0;
        CHECK(grLfbReadRegion(3,35,15,1,1,2,&v) && abs((int)v-(mode==1 ? 65535/3 : 0x1800))<=1);
        grDepthMask(1);
        quad4(30,10,40,20,mode==1 ? 1.5f : 2.5f,0,0,0xffff0000);
        CHECK(grLfbReadRegion(3,35,15,1,1,2,&v) && abs((int)v-(mode==1 ? 43690 : 0x1400))<=2);
        // Without a write the clear leaves depth alone.
        grDepthMask(0);
        grBufferClear(0,0,0x4000);
        WORD again=0;
        CHECK(grLfbReadRegion(3,35,15,1,1,2,&again) && again==v);
    }
    puts("PASS Z-buffer, W-buffer and bias");
    return 1;
}
static int fog(void) {
    BYTE t[64];
    for (int i=0;i<64;i++) t[i]=(BYTE)(i*4);
    plain();
    grFogColorValue(0x00ff00);
    grFogTable(t);
    static const float at_[]={1,1.5f,2,3,7,20,100,1000};
    for (int i=0;i<8;i++) {
        const float w=at_[i];
        const int e=(int)floorf(log2f(w)+1e-5f);
        const float amount=(e*4+8-8*ldexpf(1/w,e))*4/255; // Four steps for each doubling
        const float base[]={1-amount,amount,0}, only[]={0,amount,0}, faded[]={1-amount,0,0};
        grBufferClear(0,0,0);
        grFogMode(2);
        quad4(10,10,20,20,w,0,0,0xffff0000);
        grFogMode(2|0x100);
        quad4(30,10,40,20,w,0,0,0xffff0000);
        grFogMode(2|0x200);
        quad4(50,10,60,20,w,0,0,0xffff0000);
        CLOSE("fog table",15,15,whole(base),12); CLOSE("only fog",35,15,whole(only),12); CLOSE("only the picture",55,15,whole(faded),12);
    }
    grFogMode(1);
    quad(10,10,20,20,0x40ff0000);
    CLOSE("fog by alpha",15,15,0xbf4000,10);
    BYTE made[64];
    guFogGenerateLinear(made,2,32);
    CHECK(made[0]==0 && made[4]==0 && made[63]==255 && abs(made[16]-(int)(14*255/30.f))<=1);
    guFogGenerateExp(made,0.01f);
    CHECK(made[63]==255 && abs(made[16]-(int)((1-expf(-0.16f))*255))<=1);
    puts("PASS fog");
    return 1;
}
static int formats(void) {
    DWORD palette[256];
    for (int i=0;i<256;i++) palette[i]=0x55000000|(DWORD)i<<16|(DWORD)(255-i)<<8|0x40;
    Ncc ncc;
    memset(&ncc,0,sizeof ncc);
    for (int i=0;i<4;i++) ncc.packed[i]=(DWORD)(i*4*16+16)|(DWORD)(i*4*16+32)<<8|(DWORD)(i*4*16+48)<<16|(DWORD)(i*4*16+63)<<24;
    ncc.packed[4+1]=100u<<18|((DWORD)-40&511)<<9|20; // Red, green and blue in 9 bits each
    ncc.packed[8+2]=((DWORD)-30&511)<<18|60u<<9|((DWORD)-90&511);
    plain();
    grTexDownloadTable(0,2,palette);
    grTexDownloadTable(0,0,&ncc);
    const DWORD y=16*5+32-16; // Entry 5 is the second byte of the second word
    const struct { int format; WORD value; DWORD color; int alpha; const char *name; } list[]={
        {0,0xe3,0xff00ff,255,"332"}, {1,0x56,(y+100-30)<<16|(y-40+60)<<8|(y+20-90),255,"YIQ"}, {2,0x90,0x909090,0x90,"alpha"}, {3,0x90,0x909090,255,"gray"},
        {4,0x5c,0xcccccc,0x55,"alpha and gray of 4 bits"}, {5,0xc0,0xc03f40,255,"palette"}, {8,0x80e3,0xff00ff,0x80,"8332"},
        {9,0x8056,(y+100-30)<<16|(y-40+60)<<8|(y+20-90),0x80,"alpha and YIQ"}, {10,0xf81f,0xff00ff,255,"565"}, {11,0x7c1f,0xff00ff,0,"1555"},
        {11,0x83e0,0x00ff00,255,"1555 opaque"}, {12,0x8f0f,0xff00ff,0x88,"4444"}, {13,0x8090,0x909090,0x80,"alpha and gray"}, {14,0x80c0,0xc03f40,0x80,"alpha and palette"}};
    for (unsigned i=0;i<sizeof list/sizeof *list;i++) {
        BYTE t[128];
        for (int n=0;n<64;n++) if (list[i].format>=8) ((WORD *)t)[n]=list[i].value; else t[n]=(BYTE)list[i].value;
        Info info={5,5,3,list[i].format,t};
        grTexDownloadMipMap(0,8192,3,&info);
        grTexSource(0,8192,3,&info);
        textured();
        grAlphaBlendFunction(4,0,4,0);
        grBufferClear(0,0,0);
        quad(10,10,20,20,~0u);
        grColorCombine(0,0,1,2,1);
        grAlphaBlendFunction(1,0,4,0);
        quad(30,10,40,20,~0u);
        SHOWS(list[i].name,15,15,list[i].color);
        SHOWS(list[i].name,35,15,list[i].alpha*0x010101);
    }
    // A new palette changes a texture that stays where it is.
    BYTE t[64];
    memset(t,7,64);
    Info info={5,5,3,5,t};
    plain();
    textured();
    grTexDownloadMipMap(0,8192,3,&info);
    grTexSource(0,8192,3,&info);
    palette[7]=0xff0000;
    grTexDownloadTable(0,2,palette);
    quad(10,10,20,20,~0u);
    palette[7]=0x0000ff;
    grTexDownloadTable(0,2,palette);
    quad(30,10,40,20,~0u);
    SHOWS("first palette",15,15,0xff0000); SHOWS("second palette",35,15,0x0000ff);
    puts("PASS texture formats");
    return 1;
}
static int textures(void) {
    static WORD big[256*256];
    plain();
    textured();
    // Places in a wide texture of 256 by 64, whose coordinates go to 256 and 64
    for (int y=0;y<64;y++) for (int x=0;x<256;x++) big[y*256+x]=(WORD)((x>>3)<<11|(y>>1)<<0);
    Info info={0,0,1,10,big};
    grTexDownloadMipMap(0,0,3,&info);
    grTexSource(0,0,3,&info);
    grBufferClear(0,0,0);
    quad4(0,0,256,64,1,256,64,~0u);
    SHOWS("wide texture",200,40,(DWORD)(25<<3|25>>2)<<16|(20<<3|20>>2));
    // Perspective: halfway over the screen from w 1 to w 3 is a quarter of the way over the picture. The middle lies on
    // the edge between both triangles, from the first corner to the third, so the same holds downwards.
    V v[4]={corner(0,100,1,0,0,~0u),corner(256,100,3,256,0,~0u),corner(256,164,3,256,64,~0u),corner(0,164,1,0,64,~0u)};
    grDrawPolygonVertexList(4,v);
    SHOWS("perspective",128,132,(DWORD)(8<<3|8>>2)<<16|(8<<3|8>>2));
    // Wrapping and clamping
    quad4(0,200,64,264,1,512,64,~0u);
    SHOWS("wrapped",48,201,(DWORD)(128|4)<<16);
    grTexClampMode(0,1,1);
    quad4(0,200,64,264,1,512,64,~0u);
    SHOWS("clamped",48,201,0xff0000);
    puts("PASS coordinates");
    // Every level has its own color. Texels per pixel choose the level, cut off without a bias.
    plain();
    textured();
    static const WORD colors[]={0xf800,0x07e0,0x001f,0xffe0,0xf81f,0x07ff,0xffff,0x8410,0x4208};
    for (int split=0;split<2;split++) {
        for (int l=0;l<9;l++) {
            const int n=(256>>l)*(256>>l);
            for (int i=0;i<n;i++) big[i]=colors[l];
            for (int u=0;u<2;u++) grTexDownloadMipMapLevel(u,0,l,0,3,10,split ? 1<<u : 3,big);
        }
        info=(Info){8,0,3,10,NULL};
        for (int u=0;u<2;u++) {
            grTexSource(u,0,split ? 1<<u : 3,&info);
            grTexMipMapMode(u,1,split);
        }
        if (split) { guTexCombineFunction(0,9); guTexCombineFunction(1,1); }
        for (int l=0;l<6;l++) for (int part=0;part<2;part++) {
            const float size=256*(part ? 1/1.41421356f : 1/1.02f)/(float)(1<<l); // Slightly further than the level, or halfway
            grBufferClear(0,0,0);
            quad4(0,0,size,size,1,256,256,~0u);
            const DWORD a=wide16(colors[l]), b=wide16(colors[l+1]);
            DWORD want=a;
            if (split && part) want=((a>>1)&0x7f7f7f)+((b>>1)&0x7f7f7f);
            CLOSE(split ? "blended levels" : "level",(int)size/2-1,(int)size/2-1,want,split ? 24 : 9);
        }
    }
    puts("PASS levels in one chip and split over two");
    // The detail factor grows as the picture comes closer.
    plain();
    textured();
    solid(0,0,0xffffffff);
    solid(1,4096,0xff000000);
    guTexCombineFunction(0,6);
    grTexDetailControl(0,4,7,1);
    grBufferClear(0x123456,0,0);
    quad4(0,0,256,256,1,128,128,~0u); // Level minus one, so 5 levels under the bias
    SHOWS("detail close",100,100,0xffffff);
    grTexDetailControl(0,0,6,1);
    quad4(0,0,256,256,1,128,128,~0u);
    SHOWS("detail",100,100,0x404040);
    puts("PASS detail factor");
    // Part of a level, over a texture that was used just before
    plain();
    textured();
    solid(0,0,0xffff0000);
    WORD row[16];
    for (int i=0;i<16;i++) row[i]=0xf00f;
    quad4(0,0,8,8,1,256,256,~0u);
    grTexDownloadMipMapLevelPartial(0,0,5,5,3,12,3,row,2,3);
    quad4(0,20,8,28,1,256,256,~0u);
    SHOWS("old texture",4,2,0xff0000); SHOWS("two new rows",4,22,0x0000ff); SHOWS("two new rows",4,23,0x0000ff); SHOWS("row after",4,24,0xff0000); SHOWS("row before",4,21,0xff0000);
    // The second chip has coordinates of its own only when a hint says so.
    for (int i=0;i<64;i++) big[i]=i%8<4 ? 0xff00 : 0xf00f;
    info=(Info){5,5,3,12,big};
    grTexDownloadMipMap(1,0,3,&info);
    grTexSource(1,0,3,&info);
    guTexCombineFunction(0,2);
    for (int hint=0;hint<2;hint++) {
        V q[4]={corner(0,40,1,0,0,~0u),corner(8,40,1,64,0,~0u),corner(8,48,1,64,64,~0u),corner(0,48,1,0,64,~0u)};
        for (int i=0;i<4;i++) q[i].tmu[1].sow+=128;
        grHints(0,hint ? 16 : 0);
        grDrawPolygonVertexList(4,q);
        SHOWS("coordinates of the second chip",4,44,hint ? 0x0000ff : 0xff0000);
    }
    grHints(0,0);
    // Textures by number
    guTexMemReset();
    const DWORD free_=guTexMemQueryAvail(0);
    const DWORD id=guTexAllocateMemory(0,3,8,8,12,0,5,5,3,0,0,0,0,0.f,0);
    CHECK(id!=~0u && guTexMemQueryAvail(0)==free_-128);
    guTexDownloadMipMap(id,big,NULL);
    plain();
    textured();
    guTexSource(id);
    quad4(0,60,8,68,1,256,256,~0u);
    SHOWS("numbered texture",2,64,0xff0000); SHOWS("numbered texture",6,64,0x0000ff);
    puts("PASS writes to texture memory");
    return 1;
}
static int buffers(void) {
    Lfb l={.size=sizeof l};
    plain();
    grBufferClear(0x808080,0,0);
    CHECK(grLfbLock(1,1,0,0,0,&l) && l.stride==2048 && l.mode==0 && l.origin==0);
    for (int i=0;i<10;i++) ((WORD *)((BYTE *)l.bits+(50+i)*l.stride))[70]=0xf800;
    CHECK(grLfbUnlock(1,1) && !grLfbUnlock(1,1));
    SHOWS("written pixel",70,55,0xff0000); SHOWS("next to it",71,55,0x808080); SHOWS("below",70,60,0x808080);
    CHECK(grLfbLock(1,1,5,1,0,&l) && l.stride==4096 && l.mode==5);
    ((DWORD *)((BYTE *)l.bits+10*l.stride))[5]=0xff00ff00;
    CHECK(grLfbUnlock(1,1));
    SHOWS("written from below",5,H-11,0x00ff00);
    CHECK(grLfbLock(1,1,2,0,0,&l));
    ((WORD *)l.bits)[3]=0x801f;
    CHECK(grLfbUnlock(1,1));
    SHOWS("written with 1555",3,0,0x0000ff);
    CHECK(grLfbLock(0,1,0,0,0,&l) && l.stride==2048 && ((WORD *)((BYTE *)l.bits+55*l.stride))[70]==0xf800);
    CHECK(grLfbUnlock(0,1));
    WORD block[4*4], back[4*4];
    for (int i=0;i<16;i++) block[i]=(WORD)(i*0x1111);
    CHECK(grLfbWriteRegion(1,200,100,0,4,4,8,block) && grLfbReadRegion(1,200,100,4,4,8,back) && !memcmp(block,back,32));
    // Color and depth in one pixel
    grDepthBufferMode(1);
    CHECK(grLfbLock(1,1,12,0,0,&l) && l.stride==4096);
    ((DWORD *)l.bits)[9]=0x1234f800;
    CHECK(grLfbUnlock(1,1));
    WORD z=0;
    CHECK(grLfbReadRegion(3,9,0,1,1,2,&z) && z==0x1234);
    SHOWS("color with depth",9,0,0xff0000);
    CHECK(grLfbLock(1,3,15,0,0,&l) && l.stride==2048);
    ((WORD *)l.bits)[11]=0x4321;
    CHECK(grLfbUnlock(1,3) && grLfbReadRegion(3,11,0,1,1,2,&z) && z==0x4321);
    puts("PASS frame buffer");
    // The same way in, but through the clip window, key, tests and blending
    grBufferClear(0x000080,0,0);
    grClipWindow(0,0,300,H);
    grChromakeyMode(1);
    grChromakeyValue(0xff00ff);
    grAlphaBlendFunction(1,5,4,0);
    grLfbConstantAlpha(128);
    CHECK(grLfbLock(1,1,0,0,1,&l));
    ((WORD *)l.bits)[10]=0xf800; ((WORD *)l.bits)[11]=0xf81f; ((WORD *)l.bits)[310]=0xf800;
    CHECK(grLfbUnlock(1,1));
    SHOWS("blended pixel",10,0,0x800040); SHOWS("keyed pixel",11,0,0x000080); SHOWS("pixel outside",310,0,0x000080);
    grClipWindow(0,0,W,H);
    plain();
    grDepthBufferMode(1);
    grDepthMask(1);
    grBufferClear(0,0,1000);
    grDepthBufferFunction(4);
    grLfbConstantDepth(2000);
    CHECK(grLfbLock(1,1,0,0,1,&l));
    ((WORD *)l.bits)[10]=0xf800;
    CHECK(grLfbUnlock(1,1) && grLfbReadRegion(3,10,0,1,1,2,&z) && z==2000);
    grLfbConstantDepth(1500);
    CHECK(grLfbLock(1,1,12,0,1,&l));
    ((DWORD *)l.bits)[10]=1500u<<16|0x07e0; ((DWORD *)l.bits)[11]=1500u<<16|0x07e0;
    CHECK(grLfbUnlock(1,1));
    SHOWS("pixel behind",10,0,0xff0000); SHOWS("pixel in front",11,0,0x00ff00);
    puts("PASS frame buffer through the pixel units");
    // Two pictures that change places
    plain();
    grBufferClear(0xff0000,0,0);
    grBufferSwap(1);
    grBufferClear(0x0000ff,0,0);
    WORD v=0;
    CHECK(grLfbReadRegion(0,5,5,1,1,2,&v) && v==0xf800);
    grBufferSwap(0);
    CHECK(grLfbReadRegion(0,5,5,1,1,2,&v) && v==0x001f);
    SHOWS("the picture before",5,5,0xff0000);
    grRenderBuffer(0);
    quad(0,0,10,10,0xff00ff00);
    grRenderBuffer(1);
    CHECK(grLfbReadRegion(0,5,5,1,1,2,&v) && v==0x07e0);
    SHOWS("still there",5,5,0xff0000);
    puts("PASS swaps");
    // States come back as they were.
    BYTE state[312+16];
    memset(state,0xa5,sizeof state);
    plain();
    grConstantColorValue(0x00ff00);
    grColorCombine(1,0,1,2,0);
    grGlideGetState(state);
    for (int i=312;i<328;i++) CHECK(state[i]==0xa5);
    grConstantColorValue(0xff0000);
    grClipWindow(0,0,1,1);
    grGlideSetState(state);
    quad(10,10,20,20,~0u);
    SHOWS("state",15,15,0x00ff00);
    puts("PASS saved states");
    return 1;
}
// Rarer parts
static int rims(void) {
    plain();
    grAlphaBlendFunction(1,5,4,0);
    grBufferClear(0,0,0);
    V v[4]={corner(10,10,1,0,0,0xffff0000),corner(20,10,1,0,0,0xffff0000),corner(20,20,1,0,0,0xffff0000),corner(10,20,1,0,0,0xffff0000)};
    grAADrawPolygonVertexList(4,v);
    // The centers of the rim lie half a pixel outside.
    SHOWS("inside",10,10,0xff0000); SHOWS("inside",19,19,0xff0000);
    CLOSE("left rim",9,15,0x800000,12); CLOSE("right rim",20,15,0x800000,12); CLOSE("upper rim",15,9,0x800000,12); CLOSE("lower rim",15,20,0x800000,12);
    SHOWS("beyond the rim",8,15,0); SHOWS("beyond the rim",15,21,0);
    CHECK((at(20,20)>>16)>0x20 && (at(20,20)>>16)<0xb0); // The corner
    // Only the edges that are asked for, in both directions around
    for (int turn=0;turn<2;turn++) {
        const float x=(float)(40+turn*30);
        V a=corner(x,10,1,0,0,~0u), b=corner(x+20,10,1,0,0,~0u), c=corner(x,30,1,0,0,~0u);
        if (turn) grAADrawTriangle(&a,&c,&b,0,0,1); else grAADrawTriangle(&a,&b,&c,1,0,0);
        CLOSE("chosen edge",(int)x+5,9,0x808080,12); SHOWS("other edge",(int)x-1,15,0); SHOWS("inside",(int)x+2,12,0xffffff);
    }
    // Half transparent, where the rim has half of that
    for (int i=0;i<4;i++) { v[i].x+=100; v[i].a=128; }
    grAADrawPolygonVertexList(4,v);
    CLOSE("transparent",115,15,0x800000,12); CLOSE("transparent rim",109,15,0x400000,12);
    V a=corner(10.5f,50.5f,1,0,0,~0u), b=corner(40.5f,50.5f,1,0,0,~0u);
    grAADrawLine(&a,&b);
    SHOWS("line",25,50,0xffffff); SHOWS("beside the line",25,49,0); SHOWS("beside the line",25,51,0);
    a.y=b.y=61;
    grAADrawLine(&a,&b);
    CLOSE("line between two rows",25,60,0x808080,12); CLOSE("line between two rows",25,61,0x808080,12); SHOWS("beside it",25,62,0);
    a=corner(60,60,1,0,0,~0u);
    grAADrawPoint(&a);
    for (int i=0;i<4;i++) CLOSE("point on four pixels",59+(i&1),59+i/2,0x808080,12);
    a=corner(70.5f,60.5f,1,0,0,~0u);
    grAADrawPoint(&a);
    SHOWS("point on one pixel",70,60,0xffffff); SHOWS("beside the point",71,60,0);
    // A triangle that culling removes has no rim either.
    a=corner(200,10,1,0,0,~0u); b=corner(220,10,1,0,0,~0u);
    V c=corner(200,30,1,0,0,~0u);
    const float area=(a.x-b.x)*(b.y-c.y)-(b.x-c.x)*(a.y-b.y);
    grCullMode(area<0 ? 1 : 2);
    grAADrawTriangle(&a,&b,&c,1,1,1);
    SHOWS("culled",205,15,0); SHOWS("culled rim",205,9,0);
    puts("PASS smoothed edges");
    return 1;
}
static int stand_ins(void) {
    // The bias takes the place of the depth in the test. The depth of the pixel is written.
    for (int mode=3;mode<=4;mode++) for (int f=0;f<8;f++) for (int n=0;n<3;n++) for (int write=0;write<2;write++) {
        static const int zs[]={1000,20000,30000}, ws[]={0x1000,0x1800,0x2400}; // 0x1000 is 2, 0x1800 is 3 and 0x2400 is 5
        const int *levels=mode==3 ? zs : ws;
        plain();
        grDepthBufferMode(mode-2);
        grDepthMask(1);
        grBufferClear(0x0000ff,0,levels[1]);
        grDepthBufferMode(mode);
        grDepthBufferFunction(f);
        grDepthBiasLevel(levels[n]);
        grDepthMask(write);
        quad4(10,10,20,20,4,0,0,0xffff0000);
        const int pass=f>>n&1; // Less, equal, greater
        WORD z=0;
        CHECK(grLfbReadRegion(3,15,15,1,1,2,&z));
        const int want=pass && write ? (mode==3 ? 65535/4 : 0x2000) : levels[1];
        if (abs((int)z-want)>1) { printf("FAIL depth %d not %d, mode %d test %d bias %d write %d\n",z,want,mode,f,n,write); return 0; }
        CHECK(shows(__LINE__,"bias as depth",15,15,pass ? 0xff0000 : 0x0000ff,9));
    }
    puts("PASS tests against the bias");
    // Blending with the color before fog
    plain();
    grFogColorValue(0x00ff00);
    grFogMode(1);
    grBufferClear(0xc0c0c0,0,0);
    grAlphaBlendFunction(4,15,4,0);
    quad(10,10,20,20,0x40804020); // A quarter of fog
    CLOSE("color before fog",15,15,0xc0a030,12);
    grAlphaBlendFunction(0,15,4,0);
    quad(30,10,40,20,0x40804020);
    CLOSE("only the picture",35,15,0x603018,12);
    puts("PASS blending with the color before fog");
    // Alpha alone
    plain();
    grColorMask(1,1);
    grBufferClear(0x306090,0x40,0);
    grColorMask(0,1);
    grClipWindow(0,0,30,H);
    grBufferClear(0xffffff,0x80,0);
    grClipWindow(0,0,W,H);
    WORD a[2]={0};
    CHECK(grLfbReadRegion(4,29,5,2,1,4,a) && a[0]==0x80 && a[1]==0x40);
    SHOWS("color stays",5,5,0x306090);
    Lfb l={.size=sizeof l};
    CHECK(grLfbLock(1,2,15,0,0,&l) && ((WORD *)l.bits)[3]==0x80);
    ((WORD *)l.bits)[3]=0x20;
    CHECK(grLfbUnlock(1,2) && grLfbReadRegion(4,3,0,2,1,4,a) && a[0]==0x20 && a[1]==0x80);
    SHOWS("color stays",3,0,0x306090);
    puts("PASS alpha plane");
    return 1;
}
static int packed(void) {
    WORD plain_[8*4], runs[64], back[8*4];
    for (int i=0;i<32;i++) plain_[i]=(WORD)(i<13 ? 0xf800 : i<14 ? 0x07e0 : 0x001f);
    plain();
    grBufferClear(0,0,0);
    CHECK(guEncodeRLE16(NULL,plain_,8,4)==12 && guEncodeRLE16(runs,plain_,8,4)==12 && runs[0]==13 && runs[1]==0xf800);
    CHECK(grLfbWriteRegion(1,40,40,128,8,4,16,runs) && grLfbReadRegion(1,40,40,8,4,16,back) && !memcmp(back,plain_,sizeof back));
    WORD v=1;
    CHECK(grLfbReadRegion(1,48,40,1,1,2,&v) && !v);
    puts("PASS packed pixels");
    // Bytes of a word turned around, halves of a word changed, and both
    static const struct { int bytes, words; DWORD in; } orders[]={{0,0,0x001ff800},{1,0,0x00f81f00},{0,1,0xf800001f},{1,1,0x1f0000f8}};
    for (int i=0;i<4;i++) {
        Lfb l={.size=sizeof l};
        grBufferClear(0x808080,0,0);
        grLfbWriteColorSwizzle(orders[i].bytes,orders[i].words);
        CHECK(grLfbLock(1,1,0,0,0,&l));
        ((DWORD *)l.bits)[4]=orders[i].in;
        CHECK(grLfbUnlock(1,1));
        SHOWS("first pixel",8,0,0xff0000); SHOWS("second pixel",9,0,0x0000ff); SHOWS("left alone",7,0,0x808080); SHOWS("left alone",10,0,0x808080);
    }
    grLfbWriteColorSwizzle(0,0);
    puts("PASS orders of bytes");
    // Fog on written pixels: by the constant alpha, and by a table over the depth
    BYTE t[64];
    for (int i=0;i<64;i++) t[i]=(BYTE)(i*4);
    grFogTable(t);
    grFogColorValue(0x00ff00);
    for (int mode=1;mode<=2;mode++) {
        Lfb l={.size=sizeof l};
        grBufferClear(0,0,0);
        grFogMode(mode);
        grLfbConstantAlpha(64);
        grDepthBufferMode(2);
        grDepthBufferFunction(7);
        grLfbConstantDepth(0x4000); // 16 as a small float, which is step 16
        CHECK(grLfbLock(1,1,0,0,1,&l));
        ((WORD *)l.bits)[5]=0xf800;
        CHECK(grLfbUnlock(1,1));
        CLOSE("fog on a written pixel",5,0,0xbf4000,10);
    }
    plain();
    grLfbConstantAlpha(255);
    puts("PASS fog on written pixels");
    return 1;
}
static int files(void) {
    // Two by one with every size of number, and with both kinds of tables
    static const struct { const char *head; int format, texel, table; } kinds[]={
        {"3df v1.1\nargb4444\nlod range: 4 8\naspect ratio: 2 1\n",12,2,0}, {"3df v1.0\n# a comment\ncolor format: i8\nlod range: 4 8\naspect ratio: 2 1\n",3,1,0},
        {"3df v1.1\np8\nlod range: 4 8\naspect ratio: 2 1\n",5,1,1024}, {"3df v1.1\nyiq\nlod range: 4 8\naspect ratio: 2 1\n",1,1,80}};
    char name[MAX_PATH], temp[MAX_PATH];
    CHECK(GetTempPathA(MAX_PATH,temp) && GetTempFileNameA(temp,"3df",0,name));
    for (int k=0;k<4;k++) {
        BYTE data[2048];
        int n=0;
        const int pixels=8*4+4*2;
        for (int i=0;i<kinds[k].table;i++) data[n++]=0;
        if (kinds[k].table==1024) { data[7*4+1]=0x11; data[7*4+2]=0x22; data[7*4+3]=0x33; }
        if (kinds[k].table==80) { data[5*2+1]=0x60; data[(16+3+0)*2+1]=0x10; data[(28+6+2)*2]=0xff; data[(28+6+2)*2+1]=0xf0; } // Y 5, red of I 1, blue of Q 2 with -16
        for (int i=0;i<pixels;i++) { if (kinds[k].texel==2) data[n++]=0x8f; data[n++]=(BYTE)(kinds[k].texel==2 ? 0x10+(i>=32) : k==3 ? 0x56 : 7); }
        FILE *f=fopen(name,"wb");
        CHECK(f && fwrite(kinds[k].head,1,strlen(kinds[k].head),f) && fwrite(data,1,n,f)==(size_t)n);
        fclose(f);
        File file;
        memset(&file,0,sizeof file);
        CHECK(gu3dfGetInfo(name,&file));
        CHECK(file.width==8 && file.height==4 && file.small==6 && file.large==5 && file.aspect==2 && file.format==kinds[k].format && (int)file.size==pixels*kinds[k].texel);
        BYTE to[256];
        memset(to,0xa5,sizeof to);
        file.data=to;
        CHECK(gu3dfLoad(name,&file) && to[file.size]==0xa5);
        if (k==0) CHECK(((WORD *)to)[0]==0x8f10 && ((WORD *)to)[32]==0x8f11);
        if (k==2) CHECK(file.table.palette[7]==0x112233);
        if (k==3) CHECK(file.table.ncc.y[5]==0x60 && file.table.ncc.i[1][0]==16 && file.table.ncc.q[2][2]==-16 && file.table.ncc.packed[1]==0x6000 && file.table.ncc.packed[5]==16<<18 && file.table.ncc.packed[10]==496);
        // One byte more, and it is not such a file.
        f=fopen(name,"ab");
        CHECK(f && fputc(0,f)==0);
        fclose(f);
        CHECK(!gu3dfGetInfo(name,&file));
    }
    DeleteFileA(name);
    CHECK(!gu3dfGetInfo(name,&(File){0}));
    puts("PASS files with textures");
    return 1;
}
// The cards left the window alone, and so do we. A program can take a new size for the end of fullscreen.
static int changes;
static LRESULT CALLBACK answer(HWND w,UINT m,WPARAM a,LPARAM b) {
    changes+=m==WM_SIZE || m==WM_MOVE || m==WM_STYLECHANGED || m==WM_KILLFOCUS || m==WM_ACTIVATE;
    return DefWindowProcA(w,m,a,b);
}
static int run(void) {
    WNDCLASSA c={.lpfnWndProc=answer,.hInstance=GetModuleHandleA(NULL),.lpszClassName="glide probe"};
    RegisterClassA(&c);
    win=CreateWindowExA(hidden ? 0 : WS_EX_TOPMOST,"glide probe","LegacyMetal Glide probe",WS_OVERLAPPEDWINDOW|(hidden ? 0 : WS_VISIBLE),60,60,W,H,NULL,NULL,c.hInstance,NULL);
    CHECK(win && load());
    if (hidden) SetEnvironmentVariableA("LEGACYMETAL_HIDDEN","1");
    else SetForegroundWindow(win);
    MSG m;
    while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    const HWND focus=GetFocus();
    changes=0;
    RECT before, after;
    GetWindowRect(win,&before);
    grGlideInit();
    grSstSelect(0);
    CHECK(!grSstWinOpen((DWORD)(uintptr_t)win,255,0,0,0,2,1)); // No size, which a Voodoo2 refuses
    CHECK(grSstWinOpen((DWORD)(uintptr_t)win,7,0,0,0,2,1));
    CHECK(part==1 || combiners());
    if (part>1) { grGlideShutdown(); return 1; }
    CHECK(basics() && shapes() && pixels() && depth() && fog() && formats() && textures() && buffers() && rims() && stand_ins() && packed() && files());
    for (int i=0;i<40;i++) {
        plain();
        grBufferClear(0x203040,0,0);
        quad((float)(i*10),100,(float)(i*10+100),300,0xffffa000);
        grBufferSwap(1);
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    }
    puts("PASS forty pictures");
    GetWindowRect(win,&after);
    CHECK(EqualRect(&before,&after) && !changes && GetFocus()==focus);
    if (!hidden) CHECK(GetForegroundWindow()==win && focus==win);
    grSstWinClose();
    GetWindowRect(win,&after);
    CHECK(EqualRect(&before,&after) && !changes);
    puts("PASS window of the program left alone");
    // Once more, with the other order of colors, the other origin and another size
    CHECK(grSstWinOpen((DWORD)(uintptr_t)win,8,0,1,1,3,1) && grSstScreenWidth()==800 && grSstScreenHeight()==600);
    plain();
    grBufferClear(0x0000ff,0,0);
    SHOWS("red comes last",5,5,0xff0000);
    quad(10,10,20,20,0xff00ff00);
    SHOWS("from below",15,600-15,0x00ff00);
    grGammaCorrectionValue(1.3f);
    grDitherMode(2);
    grBufferSwap(1);
    grGlideShutdown();
    puts("PASS a second start");
    DestroyWindow(win);
    return 1;
}
// The first run on a Mac compiles some 1700 shaders, which takes its time. Only a standstill is a fault.
static DWORD WINAPI limit(void *unused) {
    (void)unused;
    for (LONG before=-1;before!=beats;Sleep(60000)) before=beats;
    puts("FAIL no progress for 60 seconds");
    ExitProcess(3);
}
int main(int n,char **a) {
    for (int i=1;i<n;i++) { hidden|=!strcmp(a[i],"--offscreen"); if (!strncmp(a[i],"--part=",7)) part=a[i][7]-'0'; }
    setvbuf(stdout,NULL,_IONBF,0);
    CloseHandle(CreateThread(NULL,0,limit,NULL,0,NULL));
    SetEnvironmentVariableA("LEGACYMETAL_VERIFY","1");
    if (!run()) return 1;
    puts("PASS probe");
    return 0;
}
