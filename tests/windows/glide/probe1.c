// The Glide before 2.3, the project's glide.dll: how it opens, its pointers into the frame buffer, and triangles, two
// chips and swaps once more. The rest is the code of Glide 2, whose probe has every combination.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int hidden;
static HWND win;
enum { W=640, H=480 };
typedef struct { float sow, tow, oow; } Tmu;
typedef struct { float x, y, z, r, g, b, ooz, a, oow; Tmu tmu[2]; } V;
typedef struct { int small, large, aspect, format; void *data; } Info;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d %s\n",__LINE__,#x); return 0; } } while (0)
#define LIST \
    F(void,grGlideInit,0,(void)) F(void,grGlideShutdown,0,(void)) F(void,grGlideGetVersion,4,(char *)) F(int,grSstQueryHardware,4,(int *)) F(void,grSstSelect,4,(int)) \
    F(int,grSstOpen,24,(int,int,int,int,int,int)) F(void,grSstPassthruMode,4,(int)) F(void,grSstOrigin,4,(int)) F(void,grGlideGetState,4,(void *)) F(void,grGlideSetState,4,(const void *)) \
    F(void,grLfbBegin,0,(void)) F(void,grLfbEnd,0,(void)) F(const DWORD *,grLfbGetReadPtr,4,(int)) F(void *,grLfbGetWritePtr,4,(int)) F(void,grLfbWriteMode,4,(int)) \
    F(void,grLfbBypassMode,4,(int)) F(void,grLfbOrigin,4,(int)) F(void,grLfbConstantAlpha,4,(int)) F(void,grLfbConstantDepth,4,(int)) \
    F(void,guFbReadRegion,24,(int,int,int,int,void *,int)) F(void,guFbWriteRegion,24,(int,int,int,int,const void *,int)) \
    F(void,grBufferClear,12,(DWORD,int,int)) F(void,grBufferSwap,4,(int)) F(void,grDrawTriangle,12,(const V *,const V *,const V *)) F(void,grDrawPolygonVertexList,8,(int,const V *)) \
    F(void,grColorCombine,20,(int,int,int,int,int)) F(void,grAlphaCombine,20,(int,int,int,int,int)) F(void,grAlphaBlendFunction,16,(int,int,int,int)) \
    F(void,grChromakeyMode,4,(int)) F(void,grChromakeyValue,4,(DWORD)) F(void,grDepthBufferMode,4,(int)) F(void,grDepthBufferFunction,4,(int)) F(void,grDepthMask,4,(int)) \
    F(void,grConstantColorValue,4,(DWORD)) F(void,grTexSource,16,(int,DWORD,DWORD,Info *)) F(void,grTexDownloadMipMap,16,(int,DWORD,DWORD,Info *)) F(void,guTexCombineFunction,8,(int,int))
#define F(result,name,size,args) static result (__stdcall *name) args;
LIST
#undef F
static int load(void) {
    HMODULE m=LoadLibraryA("glide.dll");
    CHECK(m);
#define F(result,name,size,args) *(FARPROC *)&name=GetProcAddress(m,"_" #name "@" #size); if (!name) { puts("FAIL no " #name); return 0; }
    LIST
#undef F
    return 1;
}
static DWORD wide16(WORD v) { DWORD r=v>>11, g=v>>5&63, b=v&31; return (r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2); }
// Reads as the programs did. Rows are 1024 pixels long.
static int shows(int line,const char *what,int x,int y,DWORD wanted) {
    grLfbBegin();
    const WORD *p=(const WORD *)grLfbGetReadPtr(1);
    const DWORD got=p ? wide16(p[y*1024+x]) : ~0u;
    grLfbEnd();
    int same=p!=NULL;
    for (int i=0;i<24;i+=8) same&=abs((int)(got>>i&255)-(int)(wanted>>i&255))<=9;
    if (!same) printf("FAIL line %d %s at %d,%d is %06lx not %06lx\n",line,what,x,y,got,wanted);
    return same;
}
#define SHOWS(what,x,y,c) CHECK(shows(__LINE__,what,x,y,c))
static V corner(float x,float y,float s,float t,DWORD c) {
    V v={x,y,0,(float)(c>>16&255),(float)(c>>8&255),(float)(c&255),65535,(float)(c>>24),1,{{s,t,1},{s,t,1}}};
    return v;
}
static void quad(float l,float t,float r,float b,DWORD c) {
    V v[4]={corner(l,t,0,0,c),corner(r,t,256,0,c),corner(r,b,256,256,c),corner(l,b,0,256,c)};
    grDrawPolygonVertexList(4,v);
}
static void plain(void) {
    grColorCombine(1,0,0,2,0);
    grAlphaCombine(1,0,0,2,0);
    grAlphaBlendFunction(4,0,4,0);
    grChromakeyMode(0);
    grDepthBufferMode(0);
    grDepthMask(0);
    guTexCombineFunction(0,1);
    guTexCombineFunction(1,1);
    grLfbBypassMode(0);
    grLfbWriteMode(0);
    grLfbOrigin(0);
}
static int drawing(void) {
    plain();
    grBufferClear(0x204060,0,0);
    SHOWS("clear",0,0,0x204060); SHOWS("clear",W-1,H-1,0x204060);
    quad(10,10,20,20,0xffff0000);
    SHOWS("square",10,10,0xff0000); SHOWS("square",19,19,0xff0000); SHOWS("square",20,19,0x204060);
    V a=corner(30,10,0,0,~0u), b=corner(50,10,0,0,~0u), c=corner(30,30,0,0,~0u);
    grDrawTriangle(&a,&b,&c);
    SHOWS("triangle",32,12,0xffffff); SHOWS("triangle",48,28,0x204060);
    WORD t[64];
    for (int n=0;n<2;n++) {
        for (int i=0;i<64;i++) t[i]=n ? 0xf0f8 : i%8<4 ? 0xff80 : 0xf08f;
        Info info={5,5,3,12,t};
        grTexDownloadMipMap(n,n*4096,3,&info);
        grTexSource(n,n*4096,3,&info);
    }
    grColorCombine(3,8,1,1,0);
    quad(60,10,76,26,~0u);
    SHOWS("texture",62,18,0xff8800); SHOWS("texture",74,18,0x0088ff);
    guTexCombineFunction(0,4);
    quad(80,10,96,26,~0u);
    SHOWS("two chips",82,18,0x008800); SHOWS("two chips",94,18,0x008888);
    puts("PASS triangles, textures and two chips");
    return 1;
}
static int pointers(void) {
    plain();
    grBufferClear(0x808080,0,0);
    grLfbBegin();
    WORD *p=grLfbGetWritePtr(1);
    CHECK(p);
    p[50*1024+70]=0xf800;
    const WORD *r=(const WORD *)grLfbGetReadPtr(1);
    CHECK(r && r[50*1024+70]==0xf800 && r[50*1024+71]==0x8410);
    p[50*1024+72]=0x07e0; // Still open for writing after the read
    grLfbEnd();
    SHOWS("written pixel",70,50,0xff0000); SHOWS("next to it",71,50,0x808080); SHOWS("after the read",72,50,0x00ff00);
    // A program can keep the pointers. They show the new picture after every begin.
    grBufferClear(0x0000ff,0,0);
    grLfbBegin();
    CHECK(r[50*1024+70]==0x001f);
    p[51*1024+70]=0xffff;
    grLfbEnd();
    SHOWS("kept pointer",70,51,0xffffff); SHOWS("kept pointer",70,50,0x0000ff);
    CHECK((void *)p==grLfbGetWritePtr(1) && (const DWORD *)r==grLfbGetReadPtr(1));
    // 32 bits, and rows from below
    grLfbWriteMode(4);
    grLfbOrigin(1);
    grLfbBegin();
    DWORD *d=grLfbGetWritePtr(1);
    CHECK((void *)d==(void *)p);
    d[10*1024+5]=0x00ff8000;
    grLfbEnd();
    grLfbOrigin(0);
    grLfbWriteMode(0);
    SHOWS("written from below",5,H-11,0xff8000);
    // The front picture
    grBufferSwap(0);
    grLfbBegin();
    r=(const WORD *)grLfbGetReadPtr(0);
    CHECK(r[51*1024+70]==0xffff);
    grLfbEnd();
    puts("PASS pointers into the frame buffer");
    // Through the pixel units unless a program switches that off
    grBufferClear(0x000080,0,0);
    grChromakeyMode(1);
    grChromakeyValue(0xff00ff);
    grAlphaBlendFunction(1,5,4,0);
    grLfbConstantAlpha(128);
    for (int off=0;off<2;off++) {
        grLfbBypassMode(off);
        grLfbBegin();
        p=grLfbGetWritePtr(1);
        p[off*1024+10]=0xf800;
        p[off*1024+11]=0xf81f;
        grLfbEnd();
        SHOWS("half through",10,off,off ? 0xff0000 : 0x800040); SHOWS("key",11,off,off ? 0xff00ff : 0x000080);
    }
    plain();
    grDepthBufferMode(1);
    grDepthMask(1);
    grBufferClear(0,0,1000);
    grDepthBufferFunction(4);
    for (int i=0;i<2;i++) {
        grLfbConstantDepth(i ? 500 : 2000);
        grLfbBegin();
        p=grLfbGetWritePtr(1);
        p[10+i]=0xf800;
        grLfbEnd();
    }
    SHOWS("in front",10,0,0xff0000); SHOWS("behind",11,0,0);
    grLfbBegin();
    r=(const WORD *)grLfbGetReadPtr(3);
    CHECK(r[10]==2000 && r[11]==1000);
    grLfbGetReadPtr(1);
    grLfbEnd();
    puts("PASS writes through the pixel units");
    // Regions, whose rows follow the origin for drawing
    plain();
    WORD block[16], back[16];
    for (int i=0;i<16;i++) block[i]=(WORD)(i*0x1111);
    for (int low=0;low<2;low++) {
        grBufferClear(0,0,0);
        grSstOrigin(low);
        grLfbBegin();
        grLfbGetWritePtr(1);
        guFbWriteRegion(200,100,4,4,block,8);
        memset(back,0,sizeof back);
        guFbReadRegion(200,100,4,4,back,8);
        grLfbEnd();
        grSstOrigin(0);
        CHECK(!memcmp(block,back,sizeof back));
        SHOWS("first row of a region",202,low ? H-101 : 100,wide16(block[2])); SHOWS("last row of a region",202,low ? H-104 : 103,wide16(block[14]));
    }
    puts("PASS regions");
    return 1;
}
static int rest(void) {
    BYTE state[64];
    memset(state,0xa5,sizeof state);
    plain();
    grConstantColorValue(0x00ff00);
    grColorCombine(1,0,1,2,0);
    grGlideGetState(state);
    CHECK(state[8]==0xa5); // Nobody knows how large the record of a program is
    grConstantColorValue(0xff0000);
    grGlideSetState(state);
    quad(10,10,20,20,~0u);
    SHOWS("state",15,15,0x00ff00);
    grBufferClear(0xff0000,0,0);
    grBufferSwap(1);
    grBufferClear(0x0000ff,0,0);
    grBufferSwap(1);
    SHOWS("the picture before",5,5,0xff0000);
    grSstPassthruMode(0);
    grSstPassthruMode(1);
    for (int i=0;i<30 && !hidden;i++) { // macOS takes a moment to bring the picture back
        MSG m;
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
        Sleep(10);
    }
    puts("PASS saved states and swaps");
    return 1;
}
static int run(void) {
    WNDCLASSA c={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="early glide probe"};
    RegisterClassA(&c);
    win=CreateWindowExA(hidden ? 0 : WS_EX_TOPMOST,"early glide probe","LegacyMetal early Glide probe",WS_OVERLAPPEDWINDOW|(hidden ? 0 : WS_VISIBLE),60,60,W,H,NULL,NULL,c.hInstance,NULL);
    CHECK(win && load());
    if (hidden) SetEnvironmentVariableA("LEGACYMETAL_HIDDEN","1");
    char name[80];
    int hw[64];
    grGlideGetVersion(name);
    CHECK(!strncmp(name,"Glide Version 2.1",17));
    grGlideInit();
    CHECK(grSstQueryHardware(hw) && hw[0]==1 && hw[1]==0 && hw[4]==2);
    grSstSelect(0);
    CHECK(grSstOpen(7,0,0,0,0,2)); // Without a window
    CHECK(drawing() && pointers() && rest());
    for (int i=0;i<40;i++) {
        MSG m;
        plain();
        grBufferClear(0x203040,0,0);
        quad((float)(i*10),100,(float)(i*10+100),300,0xffffa000);
        grBufferSwap(1);
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    }
    puts("PASS forty pictures");
    CHECK(grSstOpen(3,0,0,1,0,2));
    plain();
    grBufferClear(0,0,0);
    quad(10,10,20,20,0xff00ff00);
    SHOWS("from below",15,384-15,0x00ff00);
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
