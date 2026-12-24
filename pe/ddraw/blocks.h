#pragma once
// Compressed pictures: blocks of four by four pixels with two colors of 16 bits and what lies between them.
// Pixels are alpha, red, green and blue from the top. DXT2 and DXT4 keep the colors as they are given.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace blocks {
enum Alpha { ONE_BIT, FOUR_BITS, STEPS }; // DXT1, DXT2 and DXT3, DXT4 and DXT5
inline Alpha alphaOf(char number) { return number=='1' ? ONE_BIT : number<'4' ? FOUR_BITS : STEPS; }

inline uint32_t wide(uint32_t c) { return ((c>>11)*255+15)/31<<16|((c>>5&63)*255+31)/63<<8|((c&31)*255+15)/31; }
inline uint32_t narrow(const float *c) {
    const auto part=[](float v,int most) { return uint32_t(std::clamp(v,0.f,255.f)*most/255+0.5f); };
    return part(c[0],31)<<11|part(c[1],63)<<5|part(c[2],31);
}
// The four colors that two make. With three, the last one is clear.
inline void between(uint32_t a,uint32_t b,bool four,uint32_t *c) {
    c[0]=wide(a); c[1]=wide(b); c[2]=c[3]=0;
    for (int shift=0;shift<24;shift+=8) {
        const uint32_t p=c[0]>>shift&255, q=c[1]>>shift&255;
        c[2]|=(four ? (2*p+q)/3 : (p+q)/2)<<shift;
        if (four) c[3]|=(p+2*q)/3<<shift;
    }
    for (int i=0;i<4;i++) if (four || i<3) c[i]|=0xff000000;
}
inline void steps(uint32_t a,uint32_t b,uint32_t *s) {
    s[0]=a; s[1]=b;
    const uint32_t more=a>b ? 7 : 5;
    for (uint32_t i=1;i<more;i++) s[i+1]=((more-i)*a+i*b)/more;
    if (more==5) { s[6]=0; s[7]=255; }
}
inline void unpack(const uint8_t *in,Alpha kind,uint32_t *out) {
    const uint8_t *colors=kind==ONE_BIT ? in : in+8;
    const uint32_t a=colors[0]|colors[1]<<8, b=colors[2]|colors[3]<<8;
    uint32_t c[4], alpha[8];
    between(a,b,kind!=ONE_BIT || a>b,c);
    steps(in[0],in[1],alpha);
    uint64_t list;
    memcpy(&list,in,8);
    for (int n=0;n<16;n++) {
        out[n]=c[colors[4+n/4]>>n%4*2&3];
        if (kind!=ONE_BIT) out[n]=(out[n]&0xffffff)|uint32_t(kind==STEPS ? alpha[list>>(16+n*3)&7] : (list>>n*4&15)*17)<<24;
    }
}

inline int distance(uint32_t a,uint32_t b) {
    int sum=0;
    for (int shift=0;shift<24;shift+=8) { const int d=int(a>>shift&255)-int(b>>shift&255); sum+=d*d; }
    return sum;
}
struct Colors { uint16_t a, b; uint32_t list; int error; };
// The nearest of the colors for every pixel. A clear one takes the last.
inline Colors fit(const uint32_t *in,uint32_t clear,uint32_t a,uint32_t b,bool four) {
    if (four ? a<b : a>b) std::swap(a,b);
    // Two equal colors mean three steps to DXT1, where the first one still is right.
    uint32_t c[4];
    between(a,b,four,c);
    Colors out{uint16_t(a),uint16_t(b),0,0};
    for (int n=0;n<16;n++) {
        int best=3, least=1<<30;
        if (!(clear>>n&1)) for (int i=0;i<(!four ? 3 : a==b ? 1 : 4);i++) {
            const int d=distance(in[n],c[i]);
            if (d<least) { least=d; best=i; }
        } else least=0;
        out.list|=uint32_t(best)<<n*2;
        out.error+=least;
    }
    return out;
}
inline Colors packColors(const uint32_t *in,uint32_t clear) {
    const bool four=!clear;
    float mean[3]={}, spread[6]={};
    int count=0;
    const auto part=[&](int n,int i) { return float(in[n]>>(16-i*8)&255); };
    for (int n=0;n<16;n++) if (!(clear>>n&1)) { count++; for (int i=0;i<3;i++) mean[i]+=part(n,i); }
    if (!count) return fit(in,clear,0,0,false);
    for (float &m : mean) m/=count;
    for (int n=0;n<16;n++) if (!(clear>>n&1)) {
        const float d[]={part(n,0)-mean[0],part(n,1)-mean[1],part(n,2)-mean[2]};
        spread[0]+=d[0]*d[0]; spread[1]+=d[0]*d[1]; spread[2]+=d[0]*d[2]; spread[3]+=d[1]*d[1]; spread[4]+=d[1]*d[2]; spread[5]+=d[2]*d[2];
    }
    // The line along which the colors lie. It begins at the channel that varies most.
    float line[3]={spread[0],spread[1],spread[2]};
    if (spread[3]>spread[0] && spread[3]>=spread[5]) { line[0]=spread[1]; line[1]=spread[3]; line[2]=spread[4]; }
    else if (spread[5]>spread[0]) { line[0]=spread[2]; line[1]=spread[4]; line[2]=spread[5]; }
    for (int turn=0;turn<8;turn++) {
        const float v[]={line[0]*spread[0]+line[1]*spread[1]+line[2]*spread[2],line[0]*spread[1]+line[1]*spread[3]+line[2]*spread[4],line[0]*spread[2]+line[1]*spread[4]+line[2]*spread[5]};
        const float most=std::max({std::fabs(v[0]),std::fabs(v[1]),std::fabs(v[2])});
        if (most<=0) break;
        for (int i=0;i<3;i++) line[i]=v[i]/most;
    }
    int first=-1, last=-1;
    float low=0, high=0;
    for (int n=0;n<16;n++) if (!(clear>>n&1)) {
        const float at=part(n,0)*line[0]+part(n,1)*line[1]+part(n,2)*line[2];
        if (first<0 || at<low) { low=at; first=n; }
        if (last<0 || at>high) { high=at; last=n; }
    }
    float ends[2][3];
    for (int i=0;i<3;i++) { ends[0][i]=part(first,i); ends[1][i]=part(last,i); }
    Colors best=fit(in,clear,narrow(ends[0]),narrow(ends[1]),four);
    // Moves both ends to where they suit the chosen steps best.
    for (int turn=0;turn<3 && best.error;turn++) {
        static constexpr float shares[2][4]={{1,0,0.5f,0},{1,0,2/3.f,1/3.f}};
        float aa=0, ab=0, bb=0, ax[3]={}, bx[3]={};
        for (int n=0;n<16;n++) if (!(clear>>n&1)) {
            const float a=shares[four][best.list>>n*2&3], b=1-a;
            aa+=a*a; ab+=a*b; bb+=b*b;
            for (int i=0;i<3;i++) { ax[i]+=a*part(n,i); bx[i]+=b*part(n,i); }
        }
        const float whole=aa*bb-ab*ab;
        if (std::fabs(whole)<1e-4f) break;
        for (int i=0;i<3;i++) { ends[0][i]=(ax[i]*bb-bx[i]*ab)/whole; ends[1][i]=(bx[i]*aa-ax[i]*ab)/whole; }
        const Colors next=fit(in,clear,narrow(ends[0]),narrow(ends[1]),four);
        if (next.error>=best.error) break;
        best=next;
    }
    return best;
}
inline void packSteps(const uint32_t *in,uint8_t *out) {
    uint32_t least=255, most=0, inner=255, outer=0; // The last two without 0 and 255
    for (int n=0;n<16;n++) {
        const uint32_t a=in[n]>>24;
        least=std::min(least,a); most=std::max(most,a);
        if (a && a<255) { inner=std::min(inner,a); outer=std::max(outer,a); }
    }
    if (inner>outer) inner=outer=least;
    int found=1<<30;
    const uint32_t pairs[][2]={{most,least},{inner,outer}};
    for (auto &p : pairs) {
        uint32_t s[8];
        steps(p[0],p[1],s);
        uint64_t list=p[0]|p[1]<<8;
        int error=0;
        for (int n=0;n<16;n++) {
            int best=0, d=1<<30;
            for (int i=0;i<8;i++) { const int e=std::abs(int(in[n]>>24)-int(s[i])); if (e<d) { d=e; best=i; } }
            list|=uint64_t(best)<<(16+n*3);
            error+=d*d;
        }
        if (error<found) { found=error; memcpy(out,&list,8); }
    }
}
inline void pack(const uint32_t *in,Alpha kind,uint8_t *out) {
    uint32_t clear=0;
    if (kind==ONE_BIT) for (int n=0;n<16;n++) clear|=uint32_t(in[n]>>24<128)<<n;
    else if (kind==FOUR_BITS) for (int n=0;n<16;n+=2) out[n/2]=uint8_t(((in[n]>>24)*15+127)/255|((in[n+1]>>24)*15+127)/255<<4);
    else packSteps(in,out);
    const Colors c=packColors(in,clear);
    if (kind!=ONE_BIT) out+=8;
    memcpy(out,&c.a,2);
    memcpy(out+2,&c.b,2);
    memcpy(out+4,&c.list,4);
}
}
