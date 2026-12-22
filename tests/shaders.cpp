// Damaged shaders must be refused or translated, never read or write outside their memory.
// Built with the address and undefined behavior sanitizers.
#include "../shaders/dxso.h"
#include <cstdlib>
#include <memory>

int main(int argc, char **argv) {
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
