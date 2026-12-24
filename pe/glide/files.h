#pragma once
// Files with textures (3df): some lines of text, then tables and levels. TexUS describes the lines and the pixels.
// It does not describe the tables: 40 numbers of 16 bits for NCC and 256 colors for a palette are the layout known
// from tools of the time. The size of the file has to fit exactly, so that a wrong guess is refused.
#include <cstdio>
#include <string>
#include "textures.h"

struct Gu3dfHeader { uint32_t width, height; int32_t small, large, aspect, format; };
struct Gu3dfInfo {
    Gu3dfHeader header;
    union { GuNccTable ncc; uint32_t palette[256]; } table;
    void *data;
    uint32_t size;
};
static_assert(offsetof(Gu3dfInfo,table)==24);

struct TextureFile {
    int small=0, large=0, shape=3, format=0;
    uint32_t bytes=0; // Of the levels
    std::string all;
    size_t tables=0, pixels=0;

    static int formatNamed(const std::string &name) {
        static constexpr struct { const char *name; int format; } list[]={
            {"rgb332",TEX_332}, {"yiq",TEX_YIQ}, {"a8",TEX_A8}, {"i8",TEX_I8}, {"ai44",TEX_AI44}, {"p8",TEX_P8}, {"argb8332",TEX_8332}, {"ayiq8422",TEX_AYIQ},
            {"ayiq",TEX_AYIQ}, {"rgb565",TEX_565}, {"argb1555",TEX_1555}, {"argb4444",TEX_4444}, {"ai88",TEX_AI88}, {"ap88",TEX_AP88}};
        for (auto &l : list) if (name==l.name) return l.format;
        return -1;
    }
    bool read(const char *name) {
        FILE *f=name ? std::fopen(name,"rb") : nullptr;
        if (!f) return false;
        char part[4096];
        for (size_t n;(n=std::fread(part,1,sizeof part,f))>0 && all.size()<1<<20;) all.append(part,n);
        std::fclose(f);
        const bool ok=parse();
        if (!ok) std::fprintf(stderr,"LegacyMetal Glide cannot read this texture file\n");
        return ok;
    }
    bool parse() {
        size_t at=0;
        const auto line=[&](std::string &to) {
            do {
                const size_t end=all.find('\n',at);
                if (end==std::string::npos) return false;
                to=all.substr(at,end-at);
                at=end+1;
                while (!to.empty() && (to.back()=='\r' || to.back()==' ')) to.pop_back();
            } while (to.empty() || to[0]=='#');
            for (auto &c : to) if (c>='A' && c<='Z') c+=32;
            return true;
        };
        std::string text;
        int from=0, to=0, across=0, down=0;
        if (!line(text) || text.compare(0,5,"3df v") || !line(text)) return false;
        if (const size_t colon=text.find(':');colon!=std::string::npos) text.erase(0,text.find_first_not_of(' ',colon+1));
        if ((format=formatNamed(text))<0) return false;
        if (!line(text) || std::sscanf(text.c_str(),"lod range: %d %d",&from,&to)!=2) return false;
        if (!line(text) || std::sscanf(text.c_str(),"aspect ratio: %d %d",&across,&down)!=2 || across<1 || down<1) return false;
        for (shape=0;shape<=6;shape++) if (shape<=3 ? across==down<<(3-shape) : down==across<<(shape-3)) break;
        tables=at;
        const size_t table=format==TEX_YIQ || format==TEX_AYIQ ? 80 : format==TEX_P8 || format==TEX_AP88 ? 1024 : 0;
        // Files name levels by their longer side. TexUS speaks of the numbers of the chips.
        const auto numbered=[](int side) { for (int i=0;i<LEVELS;i++) if (256>>i==side) return i; return -1; };
        const int sizes[][2]={{numbered(std::min(from,to)),numbered(std::max(from,to))},{std::max(from,to),std::min(from,to)}};
        for (auto &s : sizes) {
            small=s[0]; large=s[1];
            if (!sound(small,large,shape,format)) continue;
            bytes=levelOffset(large,small+1,shape,format,3);
            if (all.size()!=at+table+bytes) continue;
            pixels=at+table;
            return true;
        }
        return false;
    }
    uint32_t number(size_t at,int size) const { // The largest byte comes first.
        uint32_t v=0;
        for (int i=0;i<size;i++) v=v<<8|uint8_t(all[at+i]);
        return v;
    }
    void table(Gu3dfInfo &to) const {
        if (format==TEX_P8 || format==TEX_AP88) for (int i=0;i<256;i++) to.table.palette[i]=number(tables+i*4,4);
        if (format!=TEX_YIQ && format!=TEX_AYIQ) return;
        auto &n=to.table.ncc;
        n={};
        const auto word=[&](int i) { return int16_t(number(tables+i*2,2)); };
        for (int i=0;i<16;i++) { n.y[i]=uint8_t(word(i)); n.packed[i/4]|=uint32_t(n.y[i])<<i%4*8; }
        for (int i=0;i<4;i++) for (int c=0;c<3;c++) {
            n.i[i][c]=word(16+i*3+c);
            n.q[i][c]=word(28+i*3+c);
            n.packed[4+i]|=uint32_t(n.i[i][c]&511)<<(18-c*9);
            n.packed[8+i]|=uint32_t(n.q[i][c]&511)<<(18-c*9);
        }
    }
    void levels(void *to) const {
        const int size=texelBytes(format);
        for (uint32_t i=0;i<bytes;i+=size) {
            const uint32_t v=number(pixels+i,size);
            std::memcpy(static_cast<char *>(to)+i,&v,size);
        }
    }
};
