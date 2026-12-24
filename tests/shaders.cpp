// Damaged shaders must be refused or translated, never read or write outside their memory.
// Built with the address and undefined behavior sanitizers.
#include "../shaders/dxso.h"
#include "../pe/glide/shader.h"
#include "../pe/glide/textures.h"
#include "../pe/ddraw/blocks.h"
#include <cstdlib>
#include <memory>

// Every choice of the Glide units has to give a shader that the translator takes.
static bool glideShaders() {
    int count=0, chained=0;
    const uint8_t functions[]={0,1,2,3,4,5,6,7,8,9,16}, factors[]={0,1,2,3,4,5,8,9,10,11,12,13};
    for (uint8_t f : functions) for (uint8_t by : factors) for (int rest=0;rest<36;rest++) {
        ShaderKey k{};
        k.units[0]={f,by,uint8_t(rest&1 ? f : 1),by,uint8_t(rest>>1&1),0,uint8_t(rest&1),0};
        k.units[1]={uint8_t(rest%3 ? 1 : 7),uint8_t(rest%2 ? 5 : 4),1,0,0,0,1,0};
        k.function=f; k.factor=by; k.local=rest&1; k.other=rest%3; k.invert=rest>>2&1;
        k.alphaFunction=f; k.alphaFactor=by; k.alphaLocal=rest%3; k.alphaOther=(rest+1)%3;
        k.chroma=rest%5==0; k.lit=rest%7==0; k.fog=rest&3; k.multiply=rest>>3&1; k.add=rest>>4&1;
        const auto code=ShaderWriter().write(k);
        dxso::Program p;
        std::string error;
        auto why=dxso::parse(code.data(),code.size(),p);
        if (why.empty()) { dxso::pixelBody(p,error); why=error; }
        if (!why.empty() || p.length!=code.size() || p.samplers.count(0)!=usesTexture(k) || p.samplers.count(1)!=usesSecond(k)) {
            fprintf(stderr,"FAIL Glide shader function %d factor %d rest %d %s\n",f,by,rest,why.c_str());
            return false;
        }
        count++;
        chained+=usesSecond(k);
    }
    // Sizes of textures
    const bool sizes=levelOffset(0,9,3,TEX_P8,3)==87381 && levelOffset(0,1,0,TEX_565,3)==16384 && levelWidth(8,0)==1 && levelHeight(7,0)==1 && levelHeight(0,6)==256 && levelWidth(0,6)==32 &&
        levelOffset(0,9,3,TEX_P8,1)+levelOffset(0,9,3,TEX_P8,2)==87381;
    if (!sizes) { fprintf(stderr,"FAIL Glide texture sizes\n"); return false; }
    fprintf(stderr,"PASS %d Glide shaders, %d with two texture chips\n",count,chained);
    return true;
}
// Packs pictures and unpacks them again. What the format can hold has to come back unchanged.
static bool packing() {
    uint32_t random=7;
    const auto next=[&](uint32_t most) { random^=random<<13; random^=random>>17; random^=random<<5; return random%most; };
    const auto worst=[](const uint32_t *a,const uint32_t *b,bool alpha) {
        int most=0;
        for (int n=0;n<16;n++) for (int s=0;s<(alpha ? 32 : 24);s+=8) most=std::max(most,std::abs(int(a[n]>>s&255)-int(b[n]>>s&255)));
        return most;
    };
    for (auto kind : {blocks::ONE_BIT,blocks::FOUR_BITS,blocks::STEPS}) {
        double sum=0;
        for (int round=0;round<100000;round++) {
            uint32_t in[16], out[16];
            uint8_t raw[16];
            const uint32_t a=blocks::wide(next(65536)), b=blocks::wide(next(65536));
            // One color, two colors, holes, and a gradient
            const int what=round%4;
            for (int n=0;n<16;n++) {
                const uint32_t alpha=what==3 ? 255 : kind==blocks::ONE_BIT ? 255 : kind==blocks::FOUR_BITS ? next(16)*17 : n%2 ? a&255 : b&255;
                in[n]=(what && next(2) ? a : b)|alpha<<24;
                if (what==2 && !next(3)) in[n]=kind==blocks::ONE_BIT ? 0 : in[n]&0xffffff;
                if (what==3) { in[n]=0xff000000; for (int s=0;s<24;s+=8) in[n]|=((a>>s&255)*(15-n)+(b>>s&255)*n)/15<<s; }
            }
            blocks::pack(in,kind,raw);
            blocks::unpack(raw,kind,out);
            const int off=worst(in,out,true);
            if (what<3 ? off>0 : off>48) { fprintf(stderr,"FAIL packing kind %d picture %d is off by %d\n",kind,what,off); return false; }
            if (what==3) for (int n=0;n<16;n++) sum+=blocks::distance(in[n],out[n]);
            // Noise only has to stay inside the memory, and hold alpha.
            for (auto &v : in) v=next(0xffffffff);
            blocks::pack(in,kind,raw);
            blocks::unpack(raw,kind,out);
            for (int n=0;n<16;n++) {
                const int alpha=std::abs(int(in[n]>>24)-int(out[n]>>24));
                if (kind==blocks::ONE_BIT ? (in[n]>>31)!=(out[n]>>31) : alpha>(kind==blocks::FOUR_BITS ? 9 : 26)) { fprintf(stderr,"FAIL packed alpha of kind %d is off by %d\n",kind,alpha); return false; }
            }
        }
        const double off=std::sqrt(sum/(25000*16*3));
        if (off>9) { // Sixteen steps between random colors in four leave about ten, if the ends stay where they are.
            fprintf(stderr,"FAIL packed gradients of kind %d are off by %.1f\n",kind,off); return false; }
        fprintf(stderr,"PASS packed pictures of kind %d, gradients off by %.2f\n",kind,off);
    }
    return true;
}
int main(int argc, char **argv) {
    if (!glideShaders() || !packing()) return 1;
    const int rounds=argc>1 ? atoi(argv[1]) : 500000;
    using namespace dxso;
    // One of each kind of instruction and operand, as tokens.
    const std::vector<std::vector<uint32_t>> seeds={
        {0xffff0300,0x0200001f,0x80000005,0x900f0000,0x0200001f,0x90000000,0xa00f0800,0x05000051,0xa00f0004,0x3f800000,0,0,0x3f000000,
         0x03000042,0x800f0000,0x90e40000,0xa0e40800,0x01000026,0xf0e40000,0x04000004,0x800f0000,0x80e40000,0xa0e40004,0xa0e40001,0x00000027,
         0x02000001,0x800f0800,0x80e40000,0xffff},
        {0xfffe0200,0x0200001f,0x80000000,0x900f0000,0x03000014,0xc00f0000,0x90e40000,0xa0e40000,0x0200002e,0xb0010000,0xa0000005,
         0x03000001,0xd00f0000,0xa0e42006,0xb0000000,0xffff},
        {0xffff0101,0x00000042,0xb00f0000,0x00000043,0xb00f0001,0xb0e40000,0x00000050,0x800f0000,0x80ff0000,0xa0e40001,0xb0e40001,0xffff},
        {0xfffe0101,78,0xd00f0000,0xa000000b,0x00000010,0xd00f0001,0xa0e4000a,0xffff}};
    uint32_t random=1;
    auto next=[&](uint32_t most) { random^=random<<13; random^=random>>17; random^=random<<5; return random%most; };
    int refused=0, translated=0;
    for (auto &s : seeds) {
        Program p;
        const std::string why=parse(s.data(),s.size(),p);
        if (!why.empty()) { fprintf(stderr,"FAIL seed %08x %s\n",s[0],why.c_str()); return 1; }
    }
    for (int i=0;i<rounds;i++) {
        auto code=seeds[i%seeds.size()];
        for (uint32_t n=1+next(4);n;n--) {
            auto &token=code[1+next(code.size()-1)];
            switch (next(4)) {
                case 0: token^=1u<<next(32); break;
                case 1: token=next(0xffffffff); break;
                case 2: token=(token&~0xffffu)|next(100); break;
                default: token=code[next(code.size())];
            }
        }
        if (!next(8)) code.resize(1+next(code.size()));
        // Exactly as long as the shader, so that any read past it is caught.
        std::unique_ptr<uint32_t[]> exact(new uint32_t[code.size()]);
        std::copy(code.begin(),code.end(),exact.get());
        Program p;
        std::string error;
        if (!parse(exact.get(),code.size(),p).empty()) { refused++; continue; }
        const auto wanted=readsOf(p);
        if (p.vertex) {
            vertexBody(p,{{0,"float4(in.a0)"}},error);
            for (auto &w : wanted) valueOf(p,w);
        } else pixelBody(p,error);
        constantAt(p);
        translated++;
    }
    fprintf(stderr,"PASS damaged shaders, %d refused and %d translated\n",refused,translated);
    return refused && translated ? 0 : 1;
}
