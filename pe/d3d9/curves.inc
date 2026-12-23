// Curved patches, rounded triangles and wrapped coordinates. Metal's own tessellation works differently, so all of
// them are worked out here and drawn as triangles. Part of d3d9.cpp.

static void loadElement(BYTE type,const BYTE *from,float *v) {
    v[0]=v[1]=v[2]=0; v[3]=1;
    auto half=[](WORD h) {
        const int power=h>>10&31, part=h&1023;
        const float size=power==0 ? ldexpf(float(part),-24) : power==31 ? (part ? NAN : INFINITY) : ldexpf(float(part+1024),power-25);
        return h&0x8000 ? -size : size;
    };
    if (type<=D3DDECLTYPE_FLOAT4) { memcpy(v,from,(type+1)*4); return; }
    if (type==D3DDECLTYPE_D3DCOLOR) { v[0]=from[2]/255.f; v[1]=from[1]/255.f; v[2]=from[0]/255.f; v[3]=from[3]/255.f; return; }
    if (type==D3DDECLTYPE_UBYTE4 || type==D3DDECLTYPE_UBYTE4N) { for (int i=0;i<4;i++) v[i]=from[i]/(type==D3DDECLTYPE_UBYTE4 ? 1.f : 255.f); return; }
    if (type==D3DDECLTYPE_UDEC3 || type==D3DDECLTYPE_DEC3N) {
        DWORD all;
        memcpy(&all,from,4);
        for (int i=0;i<3;i++) v[i]=type==D3DDECLTYPE_UDEC3 ? float(all>>(i*10)&1023) : std::max(float(LONG(all<<(22-i*10))>>22)/511,-1.f);
        return;
    }
    const int count=elementSize(type)/2;
    for (int i=0;i<count;i++) {
        WORD w;
        memcpy(&w,from+i*2,2);
        v[i]=type==D3DDECLTYPE_SHORT2 || type==D3DDECLTYPE_SHORT4 ? float(SHORT(w)) : type==D3DDECLTYPE_SHORT2N || type==D3DDECLTYPE_SHORT4N ? std::max(SHORT(w)/32767.f,-1.f) :
             type==D3DDECLTYPE_USHORT2N || type==D3DDECLTYPE_USHORT4N ? w/65535.f : half(w);
    }
}
// The layout and the values that the current streams, or vertices of the call, have for some vertices.
static bool sourceOf(const Drawing &g,const BYTE *given,UINT givenStride,Mesh &m,std::vector<const D3DVERTEXELEMENT9 *> &from) {
    if (!g.declaration) return false;
    for (auto &e : g.declaration->elements) {
        if (e.Method==D3DDECLMETHOD_LOOKUP || (given ? e.Stream!=0 : !g.streams[e.Stream].buffer)) continue;
        if (!given) g.streams[e.Stream].buffer->current();
        from.push_back(&e);
        m.elements.push_back({0,WORD(m.stride),e.Type,D3DDECLMETHOD_DEFAULT,e.Usage,e.UsageIndex});
        m.stride+=elementSize(e.Type);
    }
    (void)givenStride;
    return !from.empty();
}
static bool readVertex(const Drawing &g,const BYTE *given,UINT givenStride,UINT givenSize,const D3DVERTEXELEMENT9 &e,INT64 number,Four &out) {
    if (number<0) return false;
    auto &s=g.streams[e.Stream];
    const uint64_t at=given ? uint64_t(number)*givenStride+e.Offset : s.offset+uint64_t(number)*s.stride+e.Offset;
    if (at+elementSize(e.Type)>(given ? givenSize : s.buffer->bytes.size())) return false;
    loadElement(e.Type,(given ? given : s.buffer->bytes.data())+at,out.v);
    return true;
}

// The weights of the points that shape one place of a curve, and how they change there.
struct Curve { int first=0, count=0; float w[6]={}, d[6]={}; };
static int curveParts(D3DBASISTYPE basis,int degree,int points) {
    if (basis==D3DBASIS_BEZIER) return points>degree && (points-1)%degree==0 ? (points-1)/degree : 0;
    if (basis==D3DBASIS_BSPLINE || (basis==D3DBASIS_INTERPOLATE && degree==3)) return points>degree ? points-degree : 0;
    return 0;
}
static Curve curveAt(D3DBASISTYPE basis,int degree,int points,float t) {
    const int parts=curveParts(basis,degree,points), part=std::min(int(t*parts),parts-1);
    const float s=t*parts-part;
    Curve c;
    c.first=basis==D3DBASIS_BEZIER ? part*degree : part;
    c.count=degree+1;
    if (basis==D3DBASIS_INTERPOLATE) {
        const float w[4]={-s*(1-s)*(1-s)/2,(2-5*s*s+3*s*s*s)/2,(s+4*s*s-3*s*s*s)/2,(s*s*s-s*s)/2};
        const float d[4]={(-1+4*s-3*s*s)/2,(-10*s+9*s*s)/2,(1+8*s-9*s*s)/2,(3*s*s-2*s)/2};
        memcpy(c.w,w,sizeof w);
        memcpy(c.d,d,sizeof d);
    } else {
        // Both build each degree from the one before.
        c.w[0]=1;
        for (int n=1;n<=degree;n++) {
            float next[6]={};
            for (int i=0;i<n;i++) {
                if (basis==D3DBASIS_BEZIER) { next[i]+=c.w[i]*(1-s); next[i+1]+=c.w[i]*s; }
                else { next[i]+=c.w[i]*(i+1-s)/n; next[i+1]+=c.w[i]*(s+n-1-i)/n; }
            }
            if (n==degree) for (int i=0;i<=n;i++) c.d[i]=((i ? c.w[i-1] : 0)-(i<n ? c.w[i] : 0))*(basis==D3DBASIS_BEZIER ? n : 1);
            memcpy(c.w,next,sizeof next);
        }
    }
    for (int i=0;i<c.count;i++) c.d[i]*=parts;
    return c;
}
static int partsOf(float n) { return n>=1 ? std::min(int(n),128) : 1; }
// A place on an edge that has fewer parts than the inside moves to the nearest one that the edge has.
static float snapped(int i,int inside,int edge) { return float(int(float(i)*edge/inside+0.5f))/edge; }
static Four madeValue(BYTE method,const Four &value,const Four &alongU,const Four &alongV,float u,float v) {
    Four r;
    switch (method) {
        case D3DDECLMETHOD_PARTIALU: r=alongU; r.v[3]=1; return r;
        case D3DDECLMETHOD_PARTIALV: r=alongV; r.v[3]=1; return r;
        case D3DDECLMETHOD_CROSSUV: r=alongU.cross(alongV); r.v[3]=1; return r;
        case D3DDECLMETHOD_UV: r.v[0]=u; r.v[1]=v; r.v[3]=1; return r;
        default: return value;
    }
}
HRESULT Device::drawMesh(const Mesh &m) {
    if (m.triangles.empty()) return D3D_OK;
    auto layout=BORN(this,Declaration,this,m.elements);
    if (!layout) return E_OUTOFMEMORY;
    layout->use();
    const auto bytes=m.packed();
    Declaration *before=drawing.declaration;
    const float patchesBefore=patches;
    drawing.declaration=layout;
    patches=0;
    const HRESULT hr=draw(D3DPT_TRIANGLELIST,0,m.triangles.size()/3,0,4,{bytes.data(),UINT(bytes.size()),m.stride,m.triangles.data(),UINT(m.triangles.size()*4)});
    drawing.declaration=before;
    patches=patchesBefore;
    layout->unuse();
    return hr;
}
HRESULT Device::drawPatch(UINT handle,const float *segments,const D3DRECTPATCH_INFO *rect,const D3DTRIPATCH_INFO *tri,bool triangle) {
    Patch once, &p=handle ? patchCache[handle] : once;
    if (!rect && !tri) {
        if (!handle || p.mesh.elements.empty() || p.triangle!=triangle) return D3DERR_INVALIDCALL;
        if (!segments || !memcmp(segments,p.segments,(triangle ? 3 : 4)*4)) return drawMesh(p.mesh);
    } else {
        const float usual=patches>1 ? patches : 1;
        p={};
        p.triangle=triangle;
        for (auto &s : p.segments) s=usual;
        // Points by rows. They are kept, so that a later call can ask for other segments.
        int degree, points;
        if (triangle) {
            degree=tri->Degree;
            if (tri->Basis!=D3DBASIS_BEZIER || (degree!=1 && degree!=3 && degree!=5) || int(tri->NumVertices)!=(degree+1)*(degree+2)/2) return D3DERR_INVALIDCALL;
            points=tri->NumVertices;
            p.tri=*tri;
        } else {
            degree=rect->Degree;
            if ((degree!=1 && degree!=2 && degree!=3 && degree!=5) || rect->Width>4096 || rect->Height>4096 || !curveParts(rect->Basis,degree,rect->Width) ||
                !curveParts(rect->Basis,degree,rect->Height) || rect->Stride<rect->Width) return D3DERR_INVALIDCALL;
            points=rect->Width*rect->Height;
            p.rect=*rect;
        }
        std::vector<const D3DVERTEXELEMENT9 *> from;
        if (!sourceOf(drawing,nullptr,0,p.points,from)) return D3DERR_INVALIDCALL;
        for (auto e : from) p.methods.push_back(e->Method);
        for (int i=0;i<points;i++) for (auto e : from) {
            const INT64 number=triangle ? INT64(tri->StartVertexOffset)+i :
                (INT64(rect->StartVertexOffsetHeight)+i/rect->Width)*rect->Stride+rect->StartVertexOffsetWidth+i%rect->Width;
            Four v;
            if (!readVertex(drawing,nullptr,0,0,*e,number,v)) { p={}; return D3DERR_INVALIDCALL; }
            p.points.values.push_back(v);
        }
    }
    if (segments) memcpy(p.segments,segments,(triangle ? 3 : 4)*4);
    Mesh &m=p.mesh;
    m={};
    m.elements=p.points.elements;
    m.stride=p.points.stride;
    const size_t each=m.elements.size();
    size_t place=0;
    for (size_t e=0;e<each;e++) if (m.elements[e].Usage==D3DDECLUSAGE_POSITION && !m.elements[e].UsageIndex) place=e;
    if (!triangle) {
        const auto &r=p.rect;
        int edge[4];
        for (int i=0;i<4;i++) edge[i]=partsOf(p.segments[i]);
        const int across=std::max(edge[0],edge[2]), down=std::max(edge[1],edge[3]);
        for (int y=0;y<=down;y++) for (int x=0;x<=across;x++) {
            const float u=y==0 ? snapped(x,across,edge[0]) : y==down ? snapped(x,across,edge[2]) : float(x)/across;
            const float v=x==across ? snapped(y,down,edge[1]) : x==0 ? snapped(y,down,edge[3]) : float(y)/down;
            const Curve a=curveAt(r.Basis,r.Degree,r.Width,u), b=curveAt(r.Basis,r.Degree,r.Height,v);
            Four alongU, alongV;
            std::vector<Four> value(each);
            for (int j=0;j<b.count;j++) for (int i=0;i<a.count;i++) {
                const Four *point=&p.points.values[((b.first+j)*r.Width+a.first+i)*each];
                for (size_t e=0;e<each;e++) value[e]=value[e]+point[e]*(a.w[i]*b.w[j]);
                alongU=alongU+point[place]*(a.d[i]*b.w[j]);
                alongV=alongV+point[place]*(a.w[i]*b.d[j]);
            }
            for (size_t e=0;e<each;e++) m.values.push_back(madeValue(p.methods[e],value[e],alongU,alongV,u,v));
        }
        for (int y=0;y<down;y++) for (int x=0;x<across;x++) {
            const DWORD a=y*(across+1)+x, c=a+across+1;
            for (DWORD i : {a,a+1,c,c,a+1,c+1}) m.triangles.push_back(i);
        }
    } else {
        const int n=p.tri.Degree;
        const int edge[3]={partsOf(p.segments[0]),partsOf(p.segments[1]),partsOf(p.segments[2])}, parts=std::max({edge[0],edge[1],edge[2]});
        // The tip is the first point. The others follow in rows down to the opposite edge.
        for (int y=0;y<=parts;y++) for (int x=0;x<=y;x++) {
            float left=float(y-x)/parts, right=float(x)/parts;
            if (x==0) left=snapped(y,parts,edge[0]);
            else if (y==parts) { right=snapped(x,parts,edge[1]); left=1-right; }
            else if (x==y) right=snapped(y,parts,edge[2]);
            const float tip=1-left-right;
            Four alongU, alongV;
            std::vector<Four> value(each);
            auto weight=[&](int row,int column,int degree) {
                // Bernstein: degree! over the product of the three factorials, times the powers
                static constexpr float f[]={1,1,2,6,24,120};
                const int a=degree-row, b=row-column, c=column;
                return a<0 || b<0 || c<0 ? 0 : f[degree]/(f[a]*f[b]*f[c])*powf(tip,a)*powf(left,b)*powf(right,c);
            };
            for (int row=0,i=0;row<=n;row++) for (int column=0;column<=row;column++,i++) {
                const Four *point=&p.points.values[i*each];
                const float w=weight(row,column,n), t=n*weight(row,column,n-1);
                for (size_t e=0;e<each;e++) value[e]=value[e]+point[e]*w;
                alongU=alongU+point[place]*(n*weight(row-1,column,n-1)-t);
                alongV=alongV+point[place]*(n*weight(row-1,column-1,n-1)-t);
            }
            for (size_t e=0;e<each;e++) m.values.push_back(madeValue(p.methods[e],value[e],alongU,alongV,left,right));
        }
        auto at=[](int y,int x) { return DWORD(y*(y+1)/2+x); };
        for (int y=0;y<parts;y++) for (int x=0;x<=y;x++) {
            for (DWORD i : {at(y,x),at(y+1,x),at(y+1,x+1)}) m.triangles.push_back(i);
            if (x<y) for (DWORD i : {at(y,x),at(y+1,x+1),at(y,x+1)}) m.triangles.push_back(i);
        }
    }
    return drawMesh(m);
}
HRESULT WINAPI Device::DrawRectPatch(UINT handle,const float *segments,const D3DRECTPATCH_INFO *info) { return drawPatch(handle,segments,info,nullptr,false); }
HRESULT WINAPI Device::DrawTriPatch(UINT handle,const float *segments,const D3DTRIPATCH_INFO *info) { return drawPatch(handle,segments,nullptr,info,true); }
HRESULT WINAPI Device::DeletePatch(UINT handle) { return patchCache.erase(handle) ? D3D_OK : D3DERR_INVALIDCALL; }

// The corners of the triangles of a draw, in the order that Metal gets them, with the one for flat colors first.
static bool cornersOf(const Drawing &g,D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const void *indices,std::vector<INT64> &out) {
    const BYTE *list=static_cast<const BYTE *>(indices);
    if (indexSize && !list) {
        if (!g.indices || (uint64_t(first)+gpu_vertices(type,count))*indexSize>g.indices->bytes.size()) return false;
        list=g.indices->bytes.data()+size_t(first)*indexSize;
    }
    auto vertex=[&](UINT i) -> INT64 {
        if (!indexSize) return INT64(first)+i;
        DWORD n=0;
        memcpy(&n,list+size_t(i)*indexSize,indexSize);
        return INT64(n)+base;
    };
    for (UINT i=0;i<count;i++) {
        if (type==D3DPT_LINELIST) for (UINT n : {i*2,i*2+1}) out.push_back(vertex(n));
        else if (type==D3DPT_LINESTRIP) for (UINT n : {i,i+1}) out.push_back(vertex(n));
        else if (type==D3DPT_TRIANGLELIST) for (UINT n : {i*3,i*3+1,i*3+2}) out.push_back(vertex(n));
        else if (type==D3DPT_TRIANGLESTRIP) for (UINT n : {i,i+1+(i&1),i+2-(i&1)}) out.push_back(vertex(n));
        else for (UINT n : {i+1,i+2,0u}) out.push_back(vertex(n));
    }
    return true;
}
// Rounds every triangle by the normals at its corners. False when the vertices have none.
bool Device::roundedDraw(D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const Inline &given,HRESULT &hr) {
    Mesh m;
    std::vector<const D3DVERTEXELEMENT9 *> from;
    const BYTE *vertices=static_cast<const BYTE *>(given.vertices);
    if (type<D3DPT_TRIANGLELIST || !sourceOf(drawing,vertices,given.stride,m,from)) return false;
    int place=-1, normal=-1;
    for (size_t e=0;e<from.size();e++) {
        if (from[e]->UsageIndex) continue;
        if (from[e]->Usage==D3DDECLUSAGE_POSITION) place=int(e);
        if (from[e]->Usage==D3DDECLUSAGE_NORMAL) normal=int(e);
    }
    std::vector<INT64> corners;
    if (place<0 || normal<0 || !cornersOf(drawing,type,first,count,base,indexSize,given.indices,corners)) return false;
    const int parts=std::min(int(patches),32);
    const size_t each=from.size();
    for (size_t t=0;t+2<corners.size();t+=3) {
        std::vector<Four> at[3];
        for (int c=0;c<3;c++) for (auto e : from) {
            Four v;
            if (!readVertex(drawing,vertices,given.stride,given.vertexBytes,*e,corners[t+c],v)) { hr=D3DERR_INVALIDCALL; return true; }
            at[c].push_back(v);
        }
        const Four p[3]={at[0][place],at[1][place],at[2][place]};
        Four n[3];
        for (int c=0;c<3;c++) n[c]=at[c][normal].unit();
        // Six points on the edges, each a third along and moved onto the plane of the nearer corner, one in the middle,
        // and a normal halfway along each edge
        auto edge=[&](int a,int b) { return (p[a]*2+p[b]-n[a]*((p[b]-p[a]).dot(n[a])))*(1/3.f); };
        const Four p210=edge(0,1), p120=edge(1,0), p021=edge(1,2), p012=edge(2,1), p102=edge(2,0), p201=edge(0,2);
        const Four mean=(p210+p120+p021+p012+p102+p201)*(1/6.f), flat=(p[0]+p[1]+p[2])*(1/3.f), p111=mean+(mean-flat)*0.5f;
        auto between=[&](int a,int b) {
            const Four way=p[b]-p[a];
            const float l=way.dot(way), v=l>0 ? 2*way.dot(n[a]+n[b])/l : 0;
            return (n[a]+n[b]-way*v).unit();
        };
        const Four n110=between(0,1), n011=between(1,2), n101=between(2,0);
        const DWORD start=DWORD(m.size());
        for (int y=0;y<=parts;y++) for (int x=0;x<=y;x++) {
            const float c=float(x)/parts, b=float(y-x)/parts, a=1-b-c;
            for (size_t e=0;e<each;e++) {
                Four v=at[0][e]*a+at[1][e]*b+at[2][e]*c;
                if (int(e)==place && states[D3DRS_POSITIONDEGREE]!=D3DDEGREE_LINEAR) {
                    v=p[0]*(a*a*a)+p[1]*(b*b*b)+p[2]*(c*c*c)+p210*(3*a*a*b)+p120*(3*a*b*b)+p201*(3*a*a*c)+p021*(3*b*b*c)+p102*(3*a*c*c)+p012*(3*b*c*c)+p111*(6*a*b*c);
                    v.v[3]=1;
                }
                if (int(e)==normal) {
                    if (states[D3DRS_NORMALDEGREE]==D3DDEGREE_QUADRATIC) v=n[0]*(a*a)+n[1]*(b*b)+n[2]*(c*c)+n110*(a*b)+n011*(b*c)+n101*(a*c);
                    v=v.unit();
                }
                m.values.push_back(v);
            }
        }
        auto number=[&](int y,int x) { return start+DWORD(y*(y+1)/2+x); };
        for (int y=0;y<parts;y++) for (int x=0;x<=y;x++) {
            for (DWORD i : {number(y,x),number(y+1,x),number(y+1,x+1)}) m.triangles.push_back(i);
            if (x<y) for (DWORD i : {number(y,x),number(y+1,x+1),number(y,x+1)}) m.triangles.push_back(i);
        }
    }
    hr=drawMesh(m);
    return true;
}

// Patterned lines, a state of Direct3D 8. Each line becomes its dashes, cut at the centers of pixels, so that a dash has
// exactly the pixels that the whole line has there. The low half says how many pixels a bit stands for, the high half
// holds the bits, and the lowest one comes first. The pattern goes on along a strip and starts again with every other line.
bool linePatterns=false; // Set by Direct3D 8. The number means nothing in Direct3D 9.
bool Device::dashed(D3DPRIMITIVETYPE type) const {
    const DWORD pattern=states[10];
    return linePatterns && (pattern&0xffff) && pattern>>16!=0xffff &&
        (type==D3DPT_LINELIST || type==D3DPT_LINESTRIP || (type>=D3DPT_TRIANGLELIST && states[D3DRS_FILLMODE]==D3DFILL_WIREFRAME));
}
struct Dashes {
    DWORD pattern;
    D3DVIEWPORT9 view;
    UINT outputs; // Of four floats, with the place in clip space first
    std::vector<float> &out;
    INT64 passed=0; // Pixels since the pattern began

    void put(const float *a,const float *b,double t) {
        for (UINT i=0;i<outputs*4;i++) out.push_back(t<=0 ? a[i] : t>=1 ? b[i] : float(a[i]+(double(b[i])-a[i])*t));
    }
    void line(const float *a,const float *b) {
        // The part in front of the eye, as fractions between both ends in clip space
        double from=0, to=1;
        auto limit=[&](double at,double bt) { // Keeps what is not below zero
            if (at<0 && bt<0) to=-1;
            else if (at<0) from=std::max(from,at/(at-bt));
            else if (bt<0) to=std::min(to,at/(at-bt));
        };
        if (a[3]<=1e-6f || b[3]<=1e-6f) { limit(a[2],b[2]); limit(a[3]-1e-6,b[3]-1e-6); }
        if (!(from<to)) return;
        const double wide=view.Width/2., high=view.Height/2.;
        auto place=[&](double t,double &x,double &y,double &w) {
            w=a[3]+(double(b[3])-a[3])*t;
            x=view.X+((a[0]+(double(b[0])-a[0])*t)/w+1)*wide;
            y=view.Y+(1-(a[1]+(double(b[1])-a[1])*t)/w)*high;
        };
        double x0, y0, w0, x1, y1, w1;
        place(from,x0,y0,w0);
        place(to,x1,y1,w1);
        if (!(fabs(x1-x0)<1e12 && fabs(y1-y0)<1e12)) return;
        const bool flat=fabs(x1-x0)>=fabs(y1-y0);
        const double start=flat ? x0 : y0, end=flat ? x1 : y1, way=end<start ? -1 : 1;
        // A line has one pixel for each step along its longer side. The last one is only there when the line ends beyond its center.
        const double first=way>0 ? floor(start+0.5) : ceil(start-0.5), last=way>0 ? floor(end+0.5) : ceil(end-0.5);
        const INT64 count=INT64(fabs(last-first));
        const DWORD each=pattern&0xffff;
        auto shown=[&](INT64 n) { return pattern>>(16+(passed+n)/each%16)&1; };
        // Fractions on the screen and in clip space differ with the perspective.
        const double fromBefore=from, range=to-from;
        auto back=[&](double s) { return fromBefore+range*(s*w0/(w1+s*(w0-w1))); };
        // Dashes far outside of the view are left out, since a line can be very long.
        const double low=(flat ? view.X : view.Y)-4., beyond=(flat ? view.X+view.Width : view.Y+view.Height)+4.;
        INT64 n=INT64(std::max(0.,way>0 ? low-first : first-beyond));
        const INT64 stop=std::min(count+1,INT64(std::max(0.,way>0 ? beyond-first : first-low)));
        while (n<stop) {
            auto next=[&](INT64 k) { return k+each-(passed+k)%each; };
            if (!shown(n)) { n=next(n); continue; }
            INT64 done=next(n);
            while (done<stop && shown(done)) done=next(done);
            auto cut=[&](INT64 k) { return std::min(std::max((first+way*double(k)-start)/(end-start),0.),1.); };
            if (!n || cut(n)<1) {
                put(a,b,n ? back(cut(n)) : from);
                put(a,b,done>count ? to : back(cut(done)));
            }
            n=done;
        }
        passed+=count;
    }
};

static DWORD wrapOf(const DWORD (&states)[256],DWORD i) { return states[i<8 ? D3DRS_WRAP0+i : D3DRS_WRAP8+i-8]&15; }
// Coordinates that go the short way around, as on a tube. The vertex side runs first, then each triangle gets
// coordinates that lie next to each other, and a shader that only hands them on draws it.
// Dashed lines take the same way.
bool Device::wrappedDraw(D3DPRIMITIVETYPE type,UINT first,UINT count,INT base,UINT indexSize,const Inline &given,HRESULT &hr) {
    std::vector<INT64> corners;
    if (type<D3DPT_LINELIST || !cornersOf(drawing,type,first,count,base,indexSize,given.indices,corners) || corners.empty()) return false;
    const auto range=std::minmax_element(corners.begin(),corners.end());
    const INT64 least=*range.first, most=*range.second;
    if (least<0 || most-least>=1<<20) return false;
    Drawing::Stream before[GPU_STREAMS];
    std::copy(std::begin(drawing.streams),std::end(drawing.streams),before);
    VertexBuffer *own=nullptr;
    if (given.vertices) {
        own=BORN(this,VertexBuffer,this,D3DVERTEXBUFFER_DESC{D3DFMT_VERTEXDATA,D3DRTYPE_VERTEXBUFFER,0,D3DPOOL_DEFAULT,(given.vertexBytes+3)&~3u,0},Origin{});
        if (!own) { hr=E_OUTOFMEMORY; return true; }
        own->use();
        memcpy(own->bytes.data(),given.vertices,given.vertexBytes);
        host.write(own->id,0,own->bytes.data(),own->desc.Size,0);
        for (auto &s : drawing.streams) s={nullptr,0,0,1};
        drawing.streams[0]={own,0,given.stride,1};
    }
    GpuProcess p{};
    p.draw.primitive=D3DPT_POINTLIST;
    p.draw.copies=1;
    PixelShader *pixel=drawing.pixel;
    drawing.pixel=nullptr;
    bool usable=fill(p.draw,{},false);
    drawing.pixel=pixel;
    p.draw.fixed.flags&=~(GPU_FLAT|7u<<GPU_PLANES);
    const bool screen=p.draw.fixed.flags & GPU_PRETRANSFORMED, shader=p.draw.vertexShader;
    auto want=[&](uint32_t usage,uint32_t index) { if (p.outputs<12) p.usages[p.outputs++]=usage|index<<8; };
    want(D3DDECLUSAGE_POSITION,0);
    if (shader && drawing.vertex->program.major==3) {
        for (auto &d : drawing.vertex->program.declarations)
            if (d.reg.kind==dxso::OUTPUT && !(d.usage==D3DDECLUSAGE_POSITION && !d.index) && d.usage!=D3DDECLUSAGE_PSIZE) want(d.usage,d.index);
    } else {
        for (DWORD i=0;i<2;i++) want(D3DDECLUSAGE_COLOR,i);
        for (DWORD i=0;i<8;i++) want(D3DDECLUSAGE_TEXCOORD,i);
        want(D3DDECLUSAGE_FOG,0);
    }
    std::vector<float> rows, all;
    if (usable) {
        sendState(p.draw);
        for (INT64 at=least;at<=most && usable;at+=p.draw.count) {
            p.draw.first=UINT(at);
            p.draw.count=UINT(std::min<INT64>(most-at+1,1<<16));
            usable=host.process(p,rows);
            all.insert(all.end(),rows.begin(),rows.end());
        }
    }
    std::copy(before,before+GPU_STREAMS,drawing.streams);
    if (own) own->unuse();
    if (!usable) { hr=D3DERR_DRIVERINTERNALERROR; return true; }

    const UINT outputs=p.outputs, sides=type<=D3DPT_LINESTRIP ? 2 : 3;
    std::vector<float> out(corners.size()*outputs*4);
    for (size_t i=0;i<corners.size();i++) {
        float *to=out.data()+i*outputs*4;
        memcpy(to,all.data()+size_t(corners[i]-least)*outputs*4,outputs*16);
        if (i%sides) for (UINT o=0;o<outputs;o++) {
            const DWORD wrap=(p.usages[o]&255)==D3DDECLUSAGE_TEXCOORD && p.usages[o]>>8<16 ? wrapOf(states,p.usages[o]>>8) : 0;
            const float *start=out.data()+(i-i%sides)*outputs*4+o*4;
            for (int c=0;c<4;c++) if (wrap>>c&1) {
                const float away=to[o*4+c]-start[c];
                if (away>0.5f) to[o*4+c]-=1;
                if (away<-0.5f) to[o*4+c]+=1;
            }
        }
    }
    if (dashed(type)) {
        std::vector<float> cut;
        Dashes dashes{states[10],viewport,outputs,cut};
        const size_t row=outputs*4;
        for (size_t i=0;i+sides<=corners.size();i+=sides) {
            float *at[3];
            for (UINT c=0;c<sides;c++) at[c]=out.data()+(i+c)*row;
            // The whole line or triangle has the color of its first corner.
            if (states[D3DRS_SHADEMODE]==D3DSHADE_FLAT) for (UINT o=0;o<outputs;o++) if ((p.usages[o]&255)==D3DDECLUSAGE_COLOR)
                for (UINT c=1;c<sides;c++) memcpy(at[c]+o*4,at[0]+o*4,16);
            if (sides==2) {
                if (type==D3DPT_LINELIST) dashes.passed=0;
                dashes.line(at[0],at[1]);
                continue;
            }
            // Lines have no front, so the side is checked here. Above zero the corners run counterclockwise.
            auto part=[&](int j,int k) { return double(at[j][0])*at[k][1]-double(at[k][0])*at[j][1]; };
            const double turn=part(0,1)*at[2][3]+part(1,2)*at[0][3]+part(2,0)*at[1][3];
            if ((states[D3DRS_CULLMODE]==D3DCULL_CCW && turn>=0) || (states[D3DRS_CULLMODE]==D3DCULL_CW && turn<=0)) continue;
            dashes.passed=0;
            for (int c=0;c<3;c++) dashes.line(at[c],at[(c+1)%3]);
        }
        out.swap(cut);
    }
    // One shader for each set of values
    Drawing::Passage *through=nullptr;
    const std::vector<uint32_t> list(p.usages,p.usages+outputs);
    for (auto &x : drawing.passages) if (x.usages==list) through=&x;
    if (!through) {
        std::vector<DWORD> code={0xfffe0300};
        std::vector<D3DVERTEXELEMENT9> elements;
        for (UINT i=0;i<outputs;i++) for (DWORD kind : {0x900f0000ul,0xe00f0000ul})
            for (DWORD t : {0x0200001ful,0x80000000ul|(list[i]&255)|list[i]>>8<<16,kind|i}) code.push_back(t);
        for (UINT i=0;i<outputs;i++) {
            for (DWORD t : {0x02000001ul,0xe00f0000ul|i,0x90e40000ul|i}) code.push_back(t);
            elements.push_back({0,WORD(i*16),D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,BYTE(list[i]&255),BYTE(list[i]>>8)});
        }
        code.push_back(0xffff);
        dxso::Program parsed;
        dxso::parse(reinterpret_cast<const uint32_t *>(code.data()),code.size(),parsed);
        auto s=BORN(this,VertexShader,this,std::move(code),std::move(parsed));
        auto d=BORN(this,Declaration,this,std::move(elements));
        if (!s || !d) { delete s; delete d; hr=E_OUTOFMEMORY; return true; }
        s->use();
        d->use();
        drawing.passages.push_back({list,s,d});
        through=&drawing.passages.back();
    }
    // What the pass depends on is given in clip space now.
    float planes[6][4];
    memcpy(planes,drawing.planes,sizeof planes);
    D3DMATRIX back;
    if (!shader && !screen && (states[D3DRS_CLIPPLANEENABLE]&63) && inverse(product(drawing.transforms[0],drawing.transforms[1]),back))
        for (int i=0;i<6;i++) for (int j=0;j<4;j++) {
            drawing.planes[i][j]=0;
            for (int k=0;k<4;k++) drawing.planes[i][j]+=back.m[j][k]*planes[i][k];
        }
    const D3DVIEWPORT9 view=viewport;
    const DWORD clips=states[D3DRS_CLIPPLANEENABLE];
    if (screen) { viewport.MinZ=0; viewport.MaxZ=1; states[D3DRS_CLIPPLANEENABLE]=0; }
    VertexShader *vertex=drawing.vertex;
    Declaration *layout=drawing.declaration;
    drawing.vertex=through->shader;
    drawing.declaration=through->layout;
    unwrapped=true;
    // Dashes can be many more than the lines were.
    const bool lines=sides==2 || dashed(type);
    const size_t corner=outputs*4, portion=lines && dashed(type) ? size_t(1)<<14 : std::max<size_t>(out.size()/corner,1);
    hr=D3D_OK;
    for (size_t i=0, total=out.size()/corner;i<total && SUCCEEDED(hr);i+=portion) {
        const size_t n=std::min(portion,total-i);
        hr=draw(lines ? D3DPT_LINELIST : D3DPT_TRIANGLELIST,0,UINT(n/(lines ? 2 : 3)),0,0,{out.data()+i*corner,UINT(n*corner*4),outputs*16,nullptr,0});
    }
    unwrapped=false;
    drawing.vertex=vertex;
    drawing.declaration=layout;
    viewport=view;
    states[D3DRS_CLIPPLANEENABLE]=clips;
    memcpy(drawing.planes,planes,sizeof planes);
    return true;
}
