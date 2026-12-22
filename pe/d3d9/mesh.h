#pragma once

struct Four {
    float v[4]={};
    Four operator*(float f) const { Four r; for (int i=0;i<4;i++) r.v[i]=v[i]*f; return r; }
    Four operator+(const Four &o) const { Four r; for (int i=0;i<4;i++) r.v[i]=v[i]+o.v[i]; return r; }
    Four operator-(const Four &o) const { return *this+o*-1; }
    float dot(const Four &o) const { return v[0]*o.v[0]+v[1]*o.v[1]+v[2]*o.v[2]; }
    Four cross(const Four &o) const { Four r; for (int i=0;i<3;i++) r.v[i]=v[(i+1)%3]*o.v[(i+2)%3]-v[(i+2)%3]*o.v[(i+1)%3]; return r; }
    Four unit() const { const float n=sqrtf(dot(*this)); return n>0 ? *this*(1/n) : *this; }
};
// Vertices of any layout, with every value as four floats. Rows hold the elements of one vertex.
struct Mesh {
    std::vector<D3DVERTEXELEMENT9> elements; // All in one stream
    UINT stride=0;
    std::vector<Four> values;
    std::vector<DWORD> triangles;
    size_t size() const { return elements.empty() ? 0 : values.size()/elements.size(); }
    std::vector<BYTE> packed() const {
        std::vector<BYTE> out(size()*stride);
        for (size_t i=0;i<size();i++) for (size_t e=0;e<elements.size();e++) storeElement(elements[e].Type,values[i*elements.size()+e].v,out.data()+i*stride+elements[e].Offset);
        return out;
    }
};
