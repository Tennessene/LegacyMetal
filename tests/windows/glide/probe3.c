// Glide 3 of the project's glide3x.dll: what differs from Glide 2, and triangles, two chips, the frame buffer and swaps
// once more. The units, formats, depth and fog share their code with Glide 2, whose probe has every combination.
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int hidden;
static HWND win;
enum { W=640, H=480 };
typedef struct { int small, large, aspect, format; void *data; } Info;
typedef struct { int size; void *bits; DWORD stride; int mode, origin; } Lfb;
typedef struct { int resolution, refresh, colors, aux; } Resolution;
// An own order, with a gap and two kinds of colors
typedef struct { float s1, t1, q1; DWORD packed; float x, y, gap, r, g, b, a, q, z, s0, t0, w; } V;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d %s\n",__LINE__,#x); return 0; } } while (0)
#define LIST \
    F(void,grGlideInit,0,(void)) F(void,grGlideShutdown,0,(void)) F(DWORD,grGet,12,(DWORD,DWORD,int *)) F(const char *,grGetString,4,(DWORD)) F(int,grReset,4,(DWORD)) \
    F(FARPROC,grGetProcAddress,4,(const char *)) F(int,grQueryResolutions,8,(const Resolution *,Resolution *)) F(void,grGlideGetState,4,(void *)) F(void,grGlideSetState,4,(const void *)) \
    F(void,grGlideGetVertexLayout,4,(void *)) F(void,grGlideSetVertexLayout,4,(const void *)) F(void,grVertexLayout,12,(DWORD,int,DWORD)) \
    F(DWORD,grSstWinOpen,28,(DWORD,int,int,int,int,int,int)) F(int,grSstWinClose,4,(DWORD)) F(int,grSelectContext,4,(DWORD)) F(void,grSstOrigin,4,(int)) \
    F(void,grBufferClear,12,(DWORD,int,DWORD)) F(void,grBufferSwap,4,(DWORD)) F(void,grFinish,0,(void)) F(void,grCoordinateSpace,4,(int)) F(void,grViewport,16,(int,int,int,int)) \
    F(void,grDepthRange,8,(float,float)) F(void,grDrawTriangle,12,(const V *,const V *,const V *)) F(void,grDrawLine,8,(const V *,const V *)) F(void,grDrawPoint,4,(const V *)) \
    F(void,grDrawVertexArray,12,(DWORD,DWORD,void *)) F(void,grDrawVertexArrayContiguous,16,(DWORD,DWORD,void *,DWORD)) F(void,grCullMode,4,(int)) \
    F(void,grColorCombine,20,(int,int,int,int,int)) F(void,grAlphaCombine,20,(int,int,int,int,int)) F(void,grAlphaBlendFunction,16,(int,int,int,int)) \
    F(void,grConstantColorValue,4,(DWORD)) F(void,grDepthBufferMode,4,(int)) F(void,grDepthBufferFunction,4,(int)) F(void,grDepthMask,4,(int)) \
    F(void,grFogMode,4,(int)) F(void,grFogColorValue,4,(DWORD)) F(void,grFogTable,4,(const BYTE *)) F(DWORD,grTexCalcMemRequired,16,(int,int,int,int)) \
    F(DWORD,grTexTextureMemRequired,8,(DWORD,Info *)) F(void,grTexSource,16,(int,DWORD,DWORD,Info *)) F(void,grTexClampMode,12,(int,int,int)) \
    F(void,grTexMipMapMode,12,(int,int,int)) F(void,grTexCombine,28,(int,int,int,int,int,int,int)) F(void,grTexDownloadMipMap,16,(int,DWORD,DWORD,Info *)) \
    F(void,grTexDownloadMipMapLevel,32,(int,DWORD,int,int,int,int,DWORD,void *)) F(int,grTexDownloadMipMapLevelPartial,40,(int,DWORD,int,int,int,int,DWORD,void *,int,int)) \
    F(void,grTexDownloadTable,8,(DWORD,void *)) F(void,grTexDownloadTablePartial,16,(DWORD,void *,int,int)) F(void,grTexNCCTable,4,(DWORD)) \
    F(void,grTexMultibase,8,(int,int)) F(void,grTexMultibaseAddress,20,(int,DWORD,DWORD,DWORD,Info *)) \
    F(int,grLfbLock,24,(int,int,int,int,int,Lfb *)) F(int,grLfbUnlock,8,(int,int)) F(int,grLfbReadRegion,28,(int,DWORD,DWORD,DWORD,DWORD,DWORD,void *)) \
    F(int,grLfbWriteRegion,36,(int,DWORD,DWORD,int,DWORD,DWORD,int,int,void *)) F(void,grLoadGammaTable,16,(DWORD,DWORD *,DWORD *,DWORD *)) F(void,guGammaCorrectionRGB,12,(float,float,float)) \
    F(void,grEnable,4,(DWORD)) F(void,grDisable,4,(DWORD)) F(void,grAADrawTriangle,24,(const V *,const V *,const V *,int,int,int))
#define F(result,name,size,args) static result (__stdcall *name) args;
LIST
#undef F
static int load(void) {
    HMODULE m=LoadLibraryA("glide3x.dll");
    CHECK(m);
#define F(result,name,size,args) *(FARPROC *)&name=GetProcAddress(m,"_" #name "@" #size); if (!name) { puts("FAIL no " #name); return 0; }
    LIST
#undef F
    return 1;
}
static DWORD wide16(WORD v) { DWORD r=v>>11, g=v>>5&63, b=v&31; return (r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2); }
static int shows(int line,const char *what,int x,int y,DWORD wanted,int limit) {
    WORD v=0xdead;
    grLfbReadRegion(1,x,y,1,1,2,&v);
    const DWORD got=wide16(v);
    int same=1;
    for (int i=0;i<24;i+=8) same&=abs((int)(got>>i&255)-(int)(wanted>>i&255))<=limit;
    if (!same) printf("FAIL line %d %s at %d,%d is %06lx not %06lx\n",line,what,x,y,got,wanted);
    return same;
}
#define SHOWS(what,x,y,c) CHECK(shows(__LINE__,what,x,y,c,9))

static void usual(void) { // Places, floating colors, 1/w and two pairs of coordinates
    grReset(0x29);
    grVertexLayout(0x01,offsetof(V,x),1);
    grVertexLayout(0x02,offsetof(V,z),1);
    grVertexLayout(0x04,offsetof(V,q),1);
    grVertexLayout(0x20,offsetof(V,r),1);
    grVertexLayout(0x10,offsetof(V,a),1);
    grVertexLayout(0x40,offsetof(V,s0),1);
    grVertexLayout(0x41,offsetof(V,s1),1);
}
static V at(float x,float y,float w,float s,float t,DWORD c) {
    V v={.x=x,.y=y,.q=1/w,.w=w,.z=65535/w,.s0=s/w,.t0=t/w,.s1=s/w,.t1=t/w,.q1=1/w,.gap=NAN,.packed=0xff123456};
    v.r=(float)(c>>16&255); v.g=(float)(c>>8&255); v.b=(float)(c&255); v.a=(float)(c>>24);
    return v;
}
static void quad(float l,float t,float r,float b,DWORD c) {
    V v[4]={at(l,t,1,0,0,c),at(r,t,1,256,0,c),at(r,b,1,256,256,c),at(l,b,1,0,256,c)};
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
}
static void plain(void) {
    usual();
    grCoordinateSpace(0);
    grColorCombine(1,0,0,2,0);
    grAlphaCombine(1,0,0,2,0);
    grAlphaBlendFunction(4,0,4,0);
    grDepthBufferMode(0);
    grDepthMask(0);
    grFogMode(0);
    grCullMode(0);
    for (int i=0;i<2;i++) { grTexCombine(i,1,0,1,0,0,0); grTexClampMode(i,0,0); grTexMipMapMode(i,0,0); }
}
static void textured(void) { grColorCombine(3,8,1,1,0); grAlphaCombine(3,8,1,1,0); }

static int answers(void) {
    int v[4]={0};
    CHECK(grGet(0x02,16,v)==16 && v[0]==5 && v[1]==6 && v[2]==5);
    CHECK(!grGet(0x02,4,v) && !grGet(0x77,16,v));
    CHECK(grGet(0x13,4,v)==4 && v[0]==2);
    CHECK(grGet(0x0a,4,v)==4 && v[0]==256 && grGet(0x0b,4,v)==4 && v[0]==3 && grGet(0x04,4,v)==4 && v[0]==64);
    CHECK(grGet(0x0f,4,v)==4 && v[0]==1 && grGet(0x0d,4,v)==4 && v[0]>=2<<20);
    CHECK(grGet(0x26,16,v)==16 && v[0]==0 && v[2]==W && v[3]==H);
    CHECK(strlen(grGetString(0xa1)) && strlen(grGetString(0xa4)) && grGetString(0xa0));
    CHECK((void *)grGetProcAddress("grDrawTriangle")==(void *)grDrawTriangle && !grGetProcAddress("grDrawTri") && !grGetProcAddress("grNothing"));
    CHECK(grTexCalcMemRequired(8,8,0,5)==65536 && grTexCalcMemRequired(0,8,0,10)==174768 && grTexCalcMemRequired(7,8,3,5)==8192+2048);
    Info t={0,8,0,5,NULL};
    CHECK(grTexTextureMemRequired(1,&t)==(65536+4096+256+16+1+7)/8*8);
    Resolution want={7,-1,2,-1}, list[8];
    const int size=grQueryResolutions(&want,NULL);
    CHECK(size==2*sizeof(Resolution) && grQueryResolutions(&want,list)==size && list[0].resolution==7 && list[1].colors==2);
    CHECK(grSelectContext(1) && !grSelectContext(5));
    puts("PASS answers");
    return 1;
}
static int layouts(void) {
    plain();
    grBufferClear(0x204060,0,0);
    quad(10,10,20,20,0xffff0000);
    SHOWS("square",10,10,0xff0000); SHOWS("square",19,19,0xff0000); SHOWS("square",20,19,0x204060); SHOWS("square",9,10,0x204060);
    // The same vertices with their other color
    grVertexLayout(0x20,0,0);
    grVertexLayout(0x10,0,0);
    grVertexLayout(0x30,offsetof(V,packed),1);
    quad(30,10,40,20,0xffff0000);
    SHOWS("packed color",35,15,0x123456);
    BYTE saved[256];
    int size[1];
    CHECK(grGet(0x07,4,size)==4 && size[0]<=250);
    memset(saved,0xa5,sizeof saved);
    grGlideGetVertexLayout(saved);
    CHECK(saved[size[0]]==0xa5);
    usual();
    quad(50,10,60,20,0xffff0000);
    grGlideSetVertexLayout(saved);
    quad(70,10,80,20,0xffff0000);
    SHOWS("changed layout",55,15,0xff0000); SHOWS("layout from before",75,15,0x123456);
    puts("PASS vertex layouts");
    return 1;
}
static int kinds(void) {
    plain();
    grBufferClear(0,0,0);
    // Two triangles each, seen from the front only. In a strip every other one runs the other way.
    const DWORD c=0xff00ff00;
    V z[6]={at(0,0,1,0,0,c),at(20,0,1,0,0,c),at(0,20,1,0,0,c),at(20,20,1,0,0,c),at(0,40,1,0,0,c),at(20,40,1,0,0,c)};
    const float area=(z[0].x-z[1].x)*(z[1].y-z[2].y)-(z[1].x-z[2].x)*(z[0].y-z[1].y);
    for (int away=0;away<2;away++) {
        grBufferClear(0,0,0);
        grCullMode((area<0)==away ? 1 : 2);
        grDrawVertexArrayContiguous(4,3,z,sizeof *z);
        grDrawVertexArrayContiguous(7,3,z+3,sizeof *z);
        SHOWS("strip",3,3,away ? 0 : 0x00ff00); SHOWS("strip",17,17,away ? 0 : 0x00ff00); SHOWS("strip goes on",3,23,away ? 0 : 0x00ff00); SHOWS("strip goes on",17,37,away ? 0 : 0x00ff00);
    }
    grCullMode(0);
    V f[5]={at(40,0,1,0,0,c),at(60,0,1,0,0,c),at(60,20,1,0,0,c),at(50,30,1,0,0,c),at(40,20,1,0,0,c)};
    void *list[5];
    for (int i=0;i<5;i++) list[i]=&f[i];
    grDrawVertexArray(5,3,list);
    SHOWS("fan",57,5,0x00ff00); SHOWS("rest of the fan",42,18,0);
    grDrawVertexArray(8,2,list+3);
    SHOWS("fan goes on",42,18,0x00ff00); SHOWS("fan goes on",50,25,0x00ff00);
    for (int i=0;i<5;i++) f[i].x+=40;
    grDrawVertexArray(3,5,list);
    SHOWS("polygon",82,18,0x00ff00); SHOWS("polygon",97,5,0x00ff00);
    for (int i=0;i<3;i++) f[i].x+=40;
    grDrawVertexArray(6,3,list);
    SHOWS("triangles",137,5,0x00ff00); SHOWS("triangles",122,18,0);
    V l[4]={at(160.5f,5.5f,1,0,0,c),at(180.5f,5.5f,1,0,0,c),at(180.5f,25.5f,1,0,0,c),at(160.5f,25.5f,1,0,0,c)};
    grDrawVertexArrayContiguous(1,4,l,sizeof *l);
    SHOWS("line strip",170,5,0x00ff00); SHOWS("line strip",180,15,0x00ff00); SHOWS("line strip",170,25,0x00ff00);
    for (int i=0;i<4;i++) l[i].x+=40;
    grDrawVertexArrayContiguous(2,4,l,sizeof *l);
    SHOWS("lines",210,5,0x00ff00); SHOWS("lines",220,15,0); SHOWS("lines",210,25,0x00ff00);
    for (int i=0;i<4;i++) l[i].x+=40;
    grDrawVertexArrayContiguous(0,4,l,sizeof *l);
    SHOWS("points",240,5,0x00ff00); SHOWS("points",250,5,0); SHOWS("points",260,25,0x00ff00);
    grDrawTriangle(&z[0],&z[1],&z[2]);
    grDrawLine(&l[0],&l[1]);
    grDrawPoint(&l[2]);
    SHOWS("single line",250,5,0x00ff00);
    puts("PASS vertex arrays");
    return 1;
}
static void solid(int n,DWORD address,WORD c) {
    WORD t[64];
    for (int i=0;i<64;i++) t[i]=c;
    Info info={3,3,0,12,t};
    grTexDownloadMipMap(n,address,3,&info);
    grTexSource(n,address,3,&info);
}
static int spaces(void) {
    // Before the division by w: a square of 2 by 2 around the middle, half as large at w 2
    plain();
    grBufferClear(0,0,0);
    grCoordinateSpace(1);
    grViewport(100,100,200,100);
    grVertexLayout(0x04,0,0);
    grVertexLayout(0x03,offsetof(V,w),1);
    V v[4]={at(-1,-1,1,0,0,0),at(1,-1,1,0,0,0),at(1,1,1,0,0,0),at(-1,1,1,0,0,0)};
    for (int far_=0;far_<2;far_++) {
        for (int i=0;i<4;i++) { v[i].w=(float)(1+far_); v[i].r=far_ ? 0.f : 1.f; v[i].g=0.5f; v[i].b=0; v[i].a=1; v[i].z=0; }
        grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    }
    SHOWS("near",101,101,0xff8000); SHOWS("near",298,198,0xff8000); SHOWS("outside",99,150,0); SHOWS("outside",301,150,0);
    SHOWS("far",151,126,0x008000); SHOWS("far",248,173,0x008000); SHOWS("beside the far one",148,150,0xff8000);
    // Depth from the range, and coordinates of textures from 0 to 1
    grDepthRange(0.25f,0.75f);
    grDepthBufferMode(1);
    grDepthBufferFunction(7);
    grDepthMask(1);
    static WORD t[256*64];
    for (int y=0;y<64;y++) for (int x=0;x<256;x++) t[y*256+x]=(WORD)((x>>3)<<11|y>>1);
    Info info={8,8,2,10,t}; // 4 to 1
    grTexDownloadMipMap(0,0,3,&info);
    grTexSource(0,0,3,&info);
    textured();
    const float s[]={0,1,1,0}, u[]={0,0,1,1};
    for (int i=0;i<4;i++) { v[i].w=2; v[i].x*=2; v[i].y*=2; v[i].z=1; v[i].s0=s[i]; v[i].t0=u[i]; }
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    SHOWS("texture over all",200,150,(DWORD)(16<<3|16>>2)<<16|(16<<3|16>>2)); SHOWS("texture over all",250,125,(DWORD)(24<<3|24>>2)<<16|(8<<3|8>>2));
    WORD z=0;
    CHECK(grLfbReadRegion(3,200,150,1,1,2,&z) && abs((int)z-(int)(0.625f*65535))<=1); // z/w is a half
    grDepthRange(0,1);
    grViewport(0,0,W,H);
    grCoordinateSpace(0);
    puts("PASS clip coordinates, viewport and depth range");
    return 1;
}
static int textures(void) {
    // Two chips, whose pictures are multiplied, each with coordinates of its own
    plain();
    textured();
    solid(0,0,0xffa0);
    WORD t[64];
    for (int i=0;i<64;i++) t[i]=i%8<4 ? 0xf00f : 0xf0f0;
    Info info={3,3,0,12,t};
    grTexDownloadMipMap(1,4096,3,&info);
    grTexSource(1,4096,3,&info);
    grTexCombine(0,3,1,3,1,0,0);
    grBufferClear(0,0,0);
    V v[4]={at(10,10,1,0,0,~0u),at(26,10,1,256,0,~0u),at(26,26,1,256,256,~0u),at(10,26,1,0,256,~0u)};
    for (int i=0;i<4;i++) v[i].s1=128; // Always the right half
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    SHOWS("two chips",12,18,0x00aa00); SHOWS("two chips",24,18,0x00aa00);
    grVertexLayout(0x41,0,0); // Without its own, the second chip takes those of the first
    for (int i=0;i<4;i++) v[i].x+=30;
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    SHOWS("shared coordinates",42,18,0x000000); SHOWS("shared coordinates",54,18,0x00aa00);
    // A 1/w for the second chip alone moves what it shows.
    usual();
    grVertexLayout(0x51,offsetof(V,q1),1);
    grTexCombine(0,3,8,3,8,0,0);
    for (int i=0;i<4;i++) { v[i].x+=30; v[i].s1=64; v[i].q1=0.4f; }
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    SHOWS("own 1/w",78,18,0x00ff00);
    // Mirrored
    plain();
    textured();
    grTexDownloadMipMap(0,0,3,&info);
    grTexSource(0,0,3,&info);
    grTexClampMode(0,2,0);
    V m[4]={at(100,10,1,0,0,~0u),at(132,10,1,512,0,~0u),at(132,26,1,512,256,~0u),at(100,26,1,0,256,~0u)};
    grDrawVertexArrayContiguous(5,4,m,sizeof *m);
    SHOWS("mirrored",102,18,0x0000ff); SHOWS("mirrored",112,18,0x00ff00); SHOWS("mirrored",120,18,0x00ff00); SHOWS("mirrored",130,18,0x0000ff);
    puts("PASS two chips and mirrored textures");
    // Tables go to both chips. Shapes and levels are powers of two.
    DWORD palette[256]={0};
    palette[3]=0xff8000; palette[9]=0x0080ff;
    grTexDownloadTable(2,palette);
    static BYTE p[256*32];
    for (int n=0;n<2;n++) for (int shape=-3;shape<=3;shape+=6) {
        for (int i=0;i<(int)sizeof p;i++) p[i]=(shape>0 ? i/256<16 : i%32<16) ? 3 : 9;
        plain();
        textured();
        if (n) grTexCombine(0,3,8,3,8,0,0);
        Info wide={8,8,shape,5,p};
        grTexDownloadMipMap(n,16384,3,&wide);
        grTexSource(n,16384,3,&wide);
        const float right=shape>0 ? 256.f : 32.f, down=shape>0 ? 32.f : 256.f;
        V q[4]={at(200,10,1,0,0,~0u),at(232,10,1,right,0,~0u),at(232,42,1,right,down,~0u),at(200,42,1,0,down,~0u)};
        grDrawVertexArrayContiguous(5,4,q,sizeof *q);
        SHOWS("shape",shape>0 ? 216 : 204,shape>0 ? 14 : 26,0xff8000); SHOWS("shape",shape>0 ? 216 : 228,shape>0 ? 38 : 26,0x0080ff);
    }
    DWORD part[256]={0};
    part[9]=0x00ff00;
    grTexDownloadTablePartial(2,part,9,9);
    V q[4]={at(240,10,1,0,0,~0u),at(272,10,1,256,0,~0u),at(272,42,1,256,32,~0u),at(240,42,1,0,32,~0u)};
    grDrawVertexArrayContiguous(5,4,q,sizeof *q);
    SHOWS("part of a palette",256,38,0x00ff00); SHOWS("rest of it",256,14,0xff8000);
    // Levels, and the same ones spread over texture memory
    static WORD big[256*256];
    static const WORD colors[]={0xf800,0x07e0,0x001f,0xffe0,0xf81f,0x07ff,0xffff,0x8410,0x4208};
    plain();
    textured();
    grTexMipMapMode(0,1,0);
    Info all={0,8,0,10,NULL};
    for (int l=0;l<9;l++) {
        for (int i=0;i<(256>>l)*(256>>l);i++) big[i]=colors[l];
        grTexDownloadMipMapLevel(0,0,8-l,8,0,10,3,big);
        if (l<4) { for (int i=0;i<(256>>l)*(256>>l);i++) big[i]=(WORD)~colors[l]; grTexDownloadMipMapLevel(0,(DWORD)(1+l)<<19,8-l,8-l,0,10,3,big); }
    }
    for (int spread=0;spread<2;spread++) {
        grTexSource(0,0,3,&all);
        for (int l=0;l<4;l++) grTexMultibaseAddress(0,3-l,(DWORD)(1+l)<<19,3,&all);
        grTexMultibase(0,spread);
        for (int l=0;l<4;l++) {
            const float size=256/1.02f/(float)(1<<l);
            grBufferClear(0,0,0);
            quad(0,0,size,size,~0u);
            CHECK(shows(__LINE__,spread ? "spread level" : "level",(int)size/2-1,(int)size/2-1,wide16(spread ? (WORD)~colors[l] : colors[l]),9));
        }
    }
    grTexMultibase(0,0);
    puts("PASS tables, shapes and levels");
    return 1;
}
static int fog(void) {
    BYTE t[64];
    for (int i=0;i<64;i++) t[i]=(BYTE)(i*4);
    plain();
    grFogColorValue(0x00ff00);
    grFogTable(t);
    grFogMode(4);
    quad(10,10,20,20,0x40ff0000);
    CHECK(shows(__LINE__,"fog by alpha",15,15,0xbf4000,10));
    grFogMode(2);
    V v[4]={at(30,10,16,0,0,0xffff0000),at(40,10,16,0,0,0xffff0000),at(40,20,16,0,0,0xffff0000),at(30,20,16,0,0,0xffff0000)};
    grDrawVertexArrayContiguous(5,4,v,sizeof *v);
    CHECK(shows(__LINE__,"fog by table",35,15,0xbf4000,10)); // Step 16 of the table
    grFogMode(0);
    puts("PASS fog");
    return 1;
}
static int buffers(void) {
    Lfb l={.size=sizeof l};
    plain();
    grBufferClear(0x808080,0,0);
    CHECK(grLfbLock(1,1,0,0,0,&l) && l.stride==2048);
    ((WORD *)((BYTE *)l.bits+50*l.stride))[70]=0xf800;
    CHECK(grLfbUnlock(1,1));
    SHOWS("written pixel",70,50,0xff0000); SHOWS("next to it",71,50,0x808080);
    WORD block[16], back[16];
    for (int i=0;i<16;i++) block[i]=(WORD)(i*0x1111);
    CHECK(grLfbWriteRegion(1,200,100,0,4,4,0,8,block) && grLfbReadRegion(1,200,100,4,4,8,back) && !memcmp(block,back,32));
    CHECK(grLfbLock(0,1,0,0,0,&l) && ((WORD *)((BYTE *)l.bits+101*l.stride))[202]==block[6] && grLfbUnlock(0,1));
    grAlphaBlendFunction(4,4,4,0); // Added to what is there
    grBufferClear(0x000080,0,0);
    for (int i=0;i<16;i++) block[i]=0xf800;
    CHECK(grLfbWriteRegion(1,200,100,0,4,4,1,8,block));
    SHOWS("region through the pixel units",202,102,0xff0080);
    plain();
    puts("PASS frame buffer");
    WORD v=0;
    grBufferClear(0xff0000,0,0);
    grBufferSwap(1);
    grBufferClear(0x0000ff,0,0);
    CHECK(grLfbReadRegion(0,5,5,1,1,2,&v) && v==0xf800);
    grBufferSwap(0);
    CHECK(grLfbReadRegion(0,5,5,1,1,2,&v) && v==0x001f);
    SHOWS("the picture before",5,5,0xff0000);
    puts("PASS swaps");
    int size=0;
    static BYTE state[1024];
    CHECK(grGet(0x06,4,&size)==4 && size>0 && size<1000);
    memset(state,0xa5,sizeof state);
    grConstantColorValue(0x00ff00);
    grColorCombine(1,0,1,2,0);
    grGlideGetState(state);
    CHECK(state[size]==0xa5);
    grConstantColorValue(0xff0000);
    grGlideSetState(state);
    quad(10,10,20,20,~0u);
    SHOWS("state",15,15,0x00ff00);
    puts("PASS saved states");
    return 1;
}
static int rims(void) {
    plain();
    grAlphaBlendFunction(1,5,4,0);
    grBufferClear(0,0,0);
    grEnable(1);
    // The same square as fan, strip and polygon, whose inner edge stays as it is
    static const int modes[]={5,4,3};
    for (int m=0;m<3;m++) {
        const float l=(float)(10+m*30);
        V v[4]={at(l,10,1,0,0,0x80ffffff),at(l+10,10,1,0,0,0x80ffffff),at(l+10,20,1,0,0,0x80ffffff),at(l,20,1,0,0,0x80ffffff)};
        if (modes[m]==4) { const V last=v[2]; v[2]=v[3]; v[3]=last; }
        grDrawVertexArrayContiguous(modes[m],4,v,sizeof *v);
        const int x=(int)l;
        for (int i=0;i<10;i++) SHOWS("inside",x+i,10+i,0x808080);
        for (int i=0;i<10;i++) SHOWS("inside",x+i,19-i,0x808080);
        SHOWS("left rim",x-1,15,0x404040); SHOWS("right rim",x+10,15,0x404040); SHOWS("upper rim",x+5,9,0x404040); SHOWS("lower rim",x+5,20,0x404040);
        SHOWS("beyond",x-2,15,0);
    }
    grDisable(1);
    quad(100,10,110,20,~0u);
    SHOWS("without a rim",99,15,0);
    V a=at(130,10,1,0,0,~0u), b=at(150,10,1,0,0,~0u), c=at(130,30,1,0,0,~0u);
    grAADrawTriangle(&a,&b,&c,1,0,0);
    SHOWS("chosen edge",135,9,0x808080); SHOWS("other edge",129,15,0);
    puts("PASS smoothed edges");
    return 1;
}
static int run(void) {
    WNDCLASSA c={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="glide 3 probe"};
    RegisterClassA(&c);
    win=CreateWindowExA(hidden ? 0 : WS_EX_TOPMOST,"glide 3 probe","LegacyMetal Glide 3 probe",WS_OVERLAPPEDWINDOW|(hidden ? 0 : WS_VISIBLE),60,60,W,H,NULL,NULL,c.hInstance,NULL);
    CHECK(win && load());
    if (hidden) SetEnvironmentVariableA("LEGACYMETAL_HIDDEN","1");
    RECT before, after;
    GetWindowRect(win,&before);
    grGlideInit();
    CHECK(!grSelectContext(1));
    CHECK(!grSstWinOpen((DWORD)(uintptr_t)win,255,0,0,0,2,1)); // No size, which a Voodoo2 refuses
    const DWORD context=grSstWinOpen((DWORD)(uintptr_t)win,7,0,0,0,2,1);
    CHECK(context==1);
    CHECK(answers() && layouts() && kinds() && spaces() && textures() && fog() && buffers() && rims());
    DWORD ramp[256];
    for (int i=0;i<256;i++) ramp[i]=(DWORD)(255-i);
    grLoadGammaTable(256,ramp,ramp,ramp);
    guGammaCorrectionRGB(1.2f,1.2f,1.2f);
    guGammaCorrectionRGB(1,1,1);
    for (int i=0;i<40;i++) {
        MSG m;
        plain();
        grBufferClear(0x203040,0,0);
        quad((float)(i*10),100,(float)(i*10+100),300,0xffffa000);
        grBufferSwap(1);
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    }
    GetWindowRect(win,&after);
    CHECK(EqualRect(&before,&after));
    puts("PASS forty pictures");
    CHECK(!grSstWinClose(9) && grSstWinClose(context) && !grSelectContext(context));
    // A larger size that Glide 2 has no number for, and the other origin
    CHECK(grSstWinOpen((DWORD)(uintptr_t)win,0x11,0,0,1,2,1)==1);
    plain();
    grBufferClear(0,0,0);
    quad(10,10,20,20,0xff00ff00);
    SHOWS("from below",15,960-15,0x00ff00);
    grBufferSwap(1);
    grGlideShutdown();
    puts("PASS a second start");
    DestroyWindow(win);
    return 1;
}
static DWORD WINAPI limit(void *unused) { (void)unused; Sleep(60000); puts("FAIL probe took longer than 60 seconds"); ExitProcess(3); }
int main(int n,char **a) {
    for (int i=1;i<n;i++) hidden|=!strcmp(a[i],"--offscreen");
    setvbuf(stdout,NULL,_IONBF,0);
    CloseHandle(CreateThread(NULL,0,limit,NULL,0,NULL));
    SetEnvironmentVariableA("LEGACYMETAL_VERIFY","1");
    if (!run()) return 1;
    puts("PASS probe");
    return 0;
}
