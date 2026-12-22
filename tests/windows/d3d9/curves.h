// Curved patches, rounded triangles and coordinates that wrap around. Included by probe.c after vertices.h. Wine has
// none of these, so the expected values are those of the documented formulas.
typedef struct { float x, y, z; DWORD color; float u, v; } Bent;
#define BENT (D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1)
static int patches(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    Bent grid[7*5], tri[10];
    const float four[4]={4,4,4,4}, uneven[4]={9,2,3,7}, three[3]={6,6,6};
    static const struct { D3DBASISTYPE basis; double part; float edge; } kinds[]={{D3DBASIS_BEZIER,0.75,0.5f},{D3DBASIS_BSPLINE,23/24.,1/6.f},{D3DBASIS_INTERPOLATE,1.125,1/6.f}};
    IDirect3DVertexBuffer9 *b;
    D3DCAPS9 caps;
    HR(IDirect3DDevice9_GetDeviceCaps(dev,&caps));
    if (!(caps.DevCaps & D3DDEVCAPS_RTPATCHES) && !project) { puts("no patches here"); return 1; }
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof grid,0,BENT,D3DPOOL_MANAGED,&b,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,BENT));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,b,0,sizeof *grid));
    // A flat square from four of the points in an array with rows of seven
    memset(grid,0,sizeof grid);
    for (int i=0;i<4;i++) grid[(2+(i>>1))*7+3+(i&1)]=(Bent){i&1 ? 0.5f : -0.5f,i&2 ? -0.5f : 0.5f,0.5f,0xff4080c0,0,0};
    CHECK(fill_buffer(b,grid,sizeof grid));
    D3DRECTPATCH_INFO flat={3,2,2,2,7,D3DBASIS_BEZIER,D3DDEGREE_LINEAR};
    for (int i=0;i<2;i++) {
        CHECK(wipe(dev,BLACK));
        HR(IDirect3DDevice9_DrawRectPatch(dev,0,i ? uneven : four,&flat));
        paint(&want,AREA(16,16,48,48),0xff4080c0);
        MATCH(dev,target);
    }
    REFUSED(IDirect3DDevice9_DrawRectPatch(dev,0,four,NULL));
    REFUSED(IDirect3DDevice9_DrawRectPatch(dev,5,four,NULL)); // Nothing kept under this number
    // Kept under a number, it does not follow the buffer.
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawRectPatch(dev,5,four,&flat));
    memset(grid,0,sizeof grid);
    CHECK(fill_buffer(b,grid,sizeof grid) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawRectPatch(dev,5,NULL,NULL));
    paint(&want,AREA(16,16,48,48),0xff4080c0);
    MATCH(dev,target);
    HR(IDirect3DDevice9_DrawRectPatch(dev,5,uneven,NULL));
    MATCH(dev,target);
    HR(IDirect3DDevice9_DeletePatch(dev,5));
    REFUSED(IDirect3DDevice9_DeletePatch(dev,5));
    REFUSED(IDirect3DDevice9_DrawRectPatch(dev,5,NULL,NULL));
    // The two rows in the middle are half red. What arrives in the middle tells the weights of each basis.
    for (int k=0;k<3;k++) {
        const D3DRECTPATCH_INFO info={0,0,4,4,4,kinds[k].basis,D3DDEGREE_CUBIC};
        for (int i=0;i<16;i++) grid[i]=(Bent){-0.5f+(i&3)/3.f,0.5f-(i>>2)/3.f,0.5f,i/4==1 || i/4==2 ? 0xff800000 : 0xff000000,0,0};
        CHECK(fill_buffer(b,grid,sizeof grid) && wipe(dev,0xff0000ff));
        HR(IDirect3DDevice9_DrawRectPatch(dev,0,four,&info));
        CHECK(expect(dev,target,"middle of a patch",32,32,rgb(128/255.*kinds[k].part,0,0,1),2));
        const int out=32+(int)(kinds[k].edge*32); // Where it ends
        CHECK(expect(dev,target,"beside a patch",out+2,32,0xff0000ff,0));
        CHECK(expect(dev,target,"upper edge",32,32-(int)(kinds[k].edge*32)-2,0xff0000ff,0));
    }
    // Five rows of a longer one with two parts
    D3DRECTPATCH_INFO longer={0,0,7,4,7,D3DBASIS_BEZIER,D3DDEGREE_CUBIC};
    for (int i=0;i<28;i++) grid[i]=(Bent){-0.75f+i%7/4.f,0.5f-i/7/3.f,0.5f,i%7==3 ? 0xff00ff00 : 0xff000000,0,0};
    CHECK(fill_buffer(b,grid,sizeof grid) && wipe(dev,0xff0000ff));
    HR(IDirect3DDevice9_DrawRectPatch(dev,0,four,&longer));
    CHECK(expect(dev,target,"where two parts meet",32,32,0xff00ff00,2));
    longer.Width=6;
    REFUSED(IDirect3DDevice9_DrawRectPatch(dev,0,four,&longer));
    // A triangle with one red point in the middle, which weighs 6 of 27 there
    for (int row=0,i=0;row<4;row++) for (int c=0;c<=row;c++,i++) tri[i]=(Bent){(c-row/2.f)/2,0.75f-row*0.5f,0.5f,i==4 ? 0xffff0000 : 0xff000000,0,0};
    const D3DTRIPATCH_INFO info={0,10,D3DBASIS_BEZIER,D3DDEGREE_CUBIC};
    CHECK(fill_buffer(b,tri,sizeof tri) && wipe(dev,0xff0000ff));
    STATE(D3DRS_CULLMODE,D3DCULL_CW); // The points run against the clock
    HR(IDirect3DDevice9_DrawTriPatch(dev,0,three,&info));
    CHECK(expect(dev,target,"middle of a triangle",32,40,rgb(6/27.,0,0,1),2)); // The middle of its height
    CHECK(expect(dev,target,"inside its corner",12,54,BLACK,9));
    CHECK(expect(dev,target,"beside the triangle",14,20,0xff0000ff,0));
    STATE(D3DRS_CULLMODE,D3DCULL_CCW);
    // A normal and coordinates that the patch makes itself. The declaration says so.
    static const D3DVERTEXELEMENT9 made[]={{0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},{0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_CROSSUV,D3DDECLUSAGE_NORMAL,0},
        {0,16,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_UV,D3DDECLUSAGE_TEXCOORD,0},D3DDECL_END()};
    IDirect3DVertexDeclaration9 *d;
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    const D3DMATERIAL9 m={.Diffuse={1,1,1,1}};
    const D3DLIGHT9 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={1,0.5f,0.25f,0},.Direction={0,0,1}};
    HR(IDirect3DDevice9_CreateVertexDeclaration(dev,made,&d));
    HR(IDirect3DDevice9_SetVertexDeclaration(dev,d));
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    HR(IDirect3DDevice9_SetLight(dev,0,&sun));
    HR(IDirect3DDevice9_LightEnable(dev,0,TRUE));
    STATE(D3DRS_LIGHTING,TRUE);
    STATE(D3DRS_NORMALIZENORMALS,TRUE);
    for (int i=0;i<16;i++) grid[i]=(Bent){-0.5f+(i&3)/3.f,0.5f-(i>>2)/3.f,0.5f,0,9,9};
    const D3DRECTPATCH_INFO info4={0,0,4,4,4,D3DBASIS_BEZIER,D3DDEGREE_CUBIC};
    CHECK(fill_buffer(b,grid,sizeof grid) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawRectPatch(dev,0,four,&info4));
    paint(&want,AREA(16,16,48,48),rgb(1,0.5,0.25,1));
    MATCH(dev,target);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_NORMALIZENORMALS,FALSE);
    HR(IDirect3DDevice9_LightEnable(dev,0,FALSE));
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tile(x,y);
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawRectPatch(dev,0,four,&info4));
    CHECK(expect(dev,target,"coordinates of a patch",20,36,tile(0,2),1) && expect(dev,target,"coordinates of a patch",44,28,tile(3,1),1));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    CHECK(!IDirect3DTexture9_Release(t) && !IDirect3DVertexDeclaration9_Release(d) && !IDirect3DVertexBuffer9_Release(b));
    CHECK(!failures);
    puts("PASS curved patches");
    return 1;
}
static int rounded(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    if (!project) return 1;
    // A flat triangle stays as it is. With normals that lean outwards its upper edge bends up by a quarter of 0.6 * 0.8.
    Lit v[3]={{-0.5f,0,0.5f,0,0,-1,0xff20c0ff,0,0},{0.5f,0,0.5f,0,0,-1,0xff20c0ff,0,0},{0,-0.75f,0.5f,0,0,-1,0xff20c0ff,0,0}};
    static const WORD list[]={0,1,2};
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    HR(IDirect3DDevice9_SetNPatchMode(dev,6));
    CHECK(IDirect3DDevice9_GetNPatchMode(dev)==6 && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
    CHECK(expect(dev,target,"flat inside",32,40,0xff20c0ff,0) && expect(dev,target,"flat above",32,30,BLACK,0));
    for (int i=0;i<2;i++) { v[i].nx=i ? 0.6f : -0.6f; v[i].ny=0.8f; v[i].nz=0; }
    v[2].ny=-1; v[2].nz=0;
    for (int kind=0;kind<3;kind++) {
        if (kind==2) STATE(D3DRS_POSITIONDEGREE,D3DDEGREE_LINEAR);
        CHECK(wipe(dev,BLACK));
        if (kind) HR(IDirect3DDevice9_DrawIndexedPrimitiveUP(dev,D3DPT_TRIANGLELIST,0,3,1,list,D3DFMT_INDEX16,v,sizeof *v));
        else HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
        CHECK(expect(dev,target,"rounded edge",32,30,kind==2 ? BLACK : 0xff20c0ff,0) && expect(dev,target,"above the rounded edge",32,26,BLACK,0));
    }
    STATE(D3DRS_POSITIONDEGREE,D3DDEGREE_CUBIC);
    HR(IDirect3DDevice9_SetNPatchMode(dev,0));
    CHECK(!failures);
    puts("PASS rounded triangles");
    return 1;
}
static int wrapped(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    if (!project) return 1;
    IDirect3DTexture9 *t;
    IDirect3DVertexBuffer9 *b;
    IDirect3DIndexBuffer9 *order;
    D3DLOCKED_RECT l;
    Bent v[6];
    Vertex flat[4];
    void *p;
    static const WORD list[]={0,1,2,2,1,3};
    const float half[4]={1,0,0,0};
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tile(x,y);
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    for (int i=0;i<4;i++) {
        // From 0.9 to 0.1 sideways, and from 0.1 to 0.35 down
        v[i+2]=(Bent){i&1 ? 1 : -1,i&2 ? -1 : 1,0.5f,0xffffffff,i&1 ? 0.1f : 0.9f,i&2 ? 0.35f : 0.1f};
        flat[i]=(Vertex){i&1 ? 64 : 0,i&2 ? 64 : 0,0.5f,1,0xffffffff,i&1 ? 0.1f : 0.9f,i&2 ? 0.35f : 0.1f};
    }
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof v,0,BENT,D3DPOOL_MANAGED,&b,NULL));
    HR(IDirect3DDevice9_CreateIndexBuffer(dev,sizeof list,0,D3DFMT_INDEX16,D3DPOOL_MANAGED,&order,NULL));
    CHECK(fill_buffer(b,v,sizeof v));
    HR(IDirect3DIndexBuffer9_Lock(order,0,0,&p,0)); memcpy(p,list,sizeof list); HR(IDirect3DIndexBuffer9_Unlock(order));
    for (int wrap=0;wrap<2;wrap++) for (int kind=0;kind<6;kind++) {
        STATE(D3DRS_WRAP0,wrap ? D3DWRAPCOORD_0 : 0);
        HR(IDirect3DDevice9_SetFVF(dev,kind==1 ? VERTEX : BENT));
        if (kind>=3) CHECK(use_vertex(dev,kind==3 ? "vs_1_1\ndcl_position v0\ndcl_texcoord v1\nmov oPos, v0\nmov oT0, v1\n" :
            "vs_3_0\ndcl_position v0\ndcl_texcoord v1\ndcl_position o0\ndcl_texcoord o1\nmov o0, v0\nmov o1, v1\n",NULL));
        if (kind>=4) CHECK(use_pixel(dev,"ps_3_0\ndcl_texcoord v0.xy\ndcl_2d s0\ntexld r0, v0, s0\nmov oC0, r0\n",NULL));
        if (kind==5) { STATE(D3DRS_CLIPPLANEENABLE,1); HR(IDirect3DDevice9_SetClipPlane(dev,0,half)); }
        HR(IDirect3DDevice9_SetStreamSource(dev,0,b,0,sizeof *v));
        HR(IDirect3DDevice9_SetIndices(dev,order));
        CHECK(wipe(dev,BLACK));
        if (kind==1) HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,flat,sizeof *flat));
        else if (kind==2) HR(IDirect3DDevice9_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,2,0,4,0,2));
        else HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,2,2));
        // At a quarter: 0.95 the short way, 0.7 the long way. Beyond the middle: 0.05 or 0.3.
        CHECK(expect(dev,target,"left of the seam",16,10,kind==5 ? BLACK : tile(wrap ? 3 : 2,0),1) && expect(dev,target,"right of the seam",48,54,tile(wrap ? 0 : 1,1),1));
        HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
        HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
        STATE(D3DRS_CLIPPLANEENABLE,0);
    }
    STATE(D3DRS_WRAP0,0);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    HR(IDirect3DDevice9_SetIndices(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    CHECK(!IDirect3DTexture9_Release(t) && !IDirect3DVertexBuffer9_Release(b) && !IDirect3DIndexBuffer9_Release(order) && !failures);
    puts("PASS coordinates that wrap around");
    return 1;
}
