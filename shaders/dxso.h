#pragma once
// Reads Direct3D 9 shader bytecode, shader models 1 to 3, and writes Metal Shading Language.
//
// Ported to C++ and changed from mtld3d, windows/core/src/dxso, commit
// c25b6c50fa9257e4ec038fdf91b0ae9586337e75, https://github.com/athei/mtld3d. Its notice:
//
// Copyright (c) 2026 Alexander Theissen
//
// This software is provided 'as-is', without any express or implied
// warranty. In no event will the authors be held liable for any damages
// arising from the use of this software.
//
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
//
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
//
// 2. Altered source versions must be plainly marked as such, and must not be
//    misrepresented as being the original software.
//
// 3. This notice may not be removed or altered from any source distribution.
//
// Changes for LegacyMetal: a vertex and a pixel stage are written together, so only the
// values that the pixel stage reads pass between them. Constants of all kinds have their own
// buffers. Projected stages of the fixed pipeline are not written yet.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace dxso {
enum Kind { TEMP=0, INPUT=1, UNIFORM=2, ADDR=3, RASTOUT=4, ATTROUT=5, OUTPUT=6, CONSTINT=7, COLOROUT=8, DEPTHOUT=9, SAMPLER=10,
            CONSTBOOL=14, LOOP=15, MISC=17, LABEL=18, PREDICATE=19 };
enum Op { NOP=0, MOV, ADD, SUB, MAD, MUL, RCP, RSQ, DP3, DP4, MIN, MAX, SLT, SGE, EXP, LOG, LIT, DST, LRP, FRC, M4X4, M4X3, M3X4, M3X3,
          M3X2, CALL, CALLNZ, LOOPOP, RET, ENDLOOP, LABELOP, DCL, POW, CRS, SGN, ABS, NRM, SINCOS, REP, ENDREP, IF, IFC, ELSE, ENDIF,
          BREAK, BREAKC, MOVA, DEFB, DEFI, TEXCOORD=64, TEXKILL, TEX, TEXBEM, TEXBEML, TEXREG2AR, TEXREG2GB, TEXM3X2PAD, TEXM3X2TEX,
          TEXM3X3PAD, TEXM3X3TEX, TEXM3X3SPEC=76, TEXM3X3VSPEC, EXPP, LOGP, CND, DEF, TEXREG2RGB, TEXDP3TEX, TEXM3X2DEPTH, TEXDP3,
          TEXM3X3, TEXDEPTH, CMP, BEM, DP2ADD, DSX, DSY, TEXLDD, SETP, TEXLDL, BREAKP, PHASE=0xfffd, COMMENT=0xfffe, END=0xffff };
// Usage numbers of D3DDECLUSAGE that have a meaning here.
enum { USAGE_POSITION=0, USAGE_PSIZE=4, USAGE_TEXCOORD=5, USAGE_COLOR=10, USAGE_FOG=11 };

struct Register { int kind=0, index=0; };
struct Source {
    Register reg;
    std::array<int,4> lanes{0,1,2,3};
    int modifier=0;
    bool relative=false;
    Register by;
    int byLane=0;
};
struct Target { Register reg; int mask=15, shift=0; bool saturate=false, relative=false; Register by; int byLane=0; };
struct Instruction {
    int op=0, compare=0;
    bool stores=false, projected=false, biased=false, paired=false, predicated=false;
    Target to;
    Source predicate;
    std::vector<Source> from;
};
struct Declaration { int usage, index; Register reg; int mask; };
struct Program {
    bool vertex=false;
    int major=0, minor=0;
    bool processor() const { return vertex && minor==255; } // Made for software vertex processing
    size_t length=0; // In tokens, with the end
    std::vector<Declaration> declarations;
    std::map<int,int> samplers; // Register to 2 for flat, 3 for cube and 4 for volume textures
    std::set<int> bordered; // Samplers that mix in a border color of their own. Their second sampler is e and then the number.
    std::map<int,char> divides; // Coordinates of model 1 that a texture stage state divides, with the lane that does it
    std::map<int,std::array<float,4>> floats;
    std::map<int,std::array<int,4>> integers;
    std::map<int,bool> flags;
    std::vector<Instruction> main;
    std::map<int,std::vector<Instruction>> routines;
    // What the generated code reads from the constant buffers
    int constants=0; // Rows
    int colors=1; // Bits of the color outputs that a pixel shader writes
    bool relativeInputs=false, relative=false, usesIntegers=false, usesFlags=false, writesDepth=false, readsPlace=false, readsFace=false;
    template<class F> void each(F f) const {
        for (auto &i : main) f(i);
        for (auto &r : routines) for (auto &i : r.second) f(i);
    }
};

static inline bool hasTarget(int op) {
    if (op>=MOV && op<=M3X2) return true;
    if (op>=POW && op<=SINCOS) return true;
    if (op==MOVA || (op>=TEXCOORD && op<=CND) || (op>=TEXREG2RGB && op<=TEXLDL)) return true;
    return false;
}

// Returns an empty string, or why the bytecode was refused. Never reads past size tokens.
static inline std::string parse(const uint32_t *code, size_t size, Program &p) {
    size_t at=0;
    bool cut=false;
    auto next=[&]() -> uint32_t {
        if (at>=size) { cut=true; return 0; }
        return code[at++];
    };
    const uint32_t version=next();
    p.vertex=version>>16==0xfffe;
    p.major=version>>8&255;
    p.minor=version&255;
    if (cut || (!p.vertex && version>>16!=0xffff)) return "no shader version";
    if (!(p.major==2 || p.major==3 || (p.major==1 && (p.vertex ? p.minor==1 : p.minor<=4)))) return "unknown shader model";
    std::string wrong;
    auto reg=[&](uint32_t token) {
        const int kind=int(token>>28&7)|int(token>>11&3)<<3;
        int index=token&0x7ff;
        // Three more banks continue the constants of software vertex processing.
        if (kind>=11 && kind<=13) { index+=2048*(kind-10); return Register{UNIFORM,index}; }
        if (kind==16 || kind>19) wrong="unknown register type "+std::to_string(kind);
        // The generated code has arrays of these sizes.
        static const int limits[]={32,16,8192,8,3,2,12,16,4,1,16,0,0,0,16,1,0,2,2048,1};
        const bool wide=p.processor() && (kind==CONSTINT || kind==CONSTBOOL);
        if (kind<20 && index>=(wide ? 2048 : limits[kind])) wrong="register beyond the last one";
        return Register{kind,index};
    };
    auto target=[&] {
        const uint32_t t=next();
        Target d;
        d.reg=reg(t);
        if (t&1<<13) {
            // Only the outputs of model 3 can be chosen while the shader runs.
            if (!p.vertex || p.major!=3 || d.reg.kind!=OUTPUT) wrong="relative destination";
            else {
                const uint32_t r=next();
                d.relative=true;
                d.by=reg(r);
                d.byLane=r>>16&3;
            }
        }
        d.mask=t>>16&15;
        d.saturate=t>>20&1;
        d.shift=int(t>>24&15);
        if (d.shift&8) d.shift-=16;
        return d;
    };
    auto source=[&] {
        const uint32_t t=next();
        Source s;
        s.reg=reg(t);
        for (int i=0;i<4;i++) s.lanes[i]=t>>(16+i*2)&3;
        s.modifier=t>>24&15;
        if (t&1<<13) {
            s.relative=true;
            s.by={ADDR,0};
            // Shader model 1 has only one address register and does not name it.
            if (p.major>=2) {
                const uint32_t r=next();
                s.by=reg(r);
                s.byLane=r>>16&3;
            }
        }
        return s;
    };
    std::vector<Instruction> *body=&p.main;
    for (;;) {
        const uint32_t token=next();
        const int op=token&0xffff;
        if (cut) return "the shader has no end";
        if (op==END) break;
        if (op==COMMENT) {
            const size_t skip=token>>16&0x7fff;
            if (skip>size-at) return "cut comment";
            at+=skip;
            continue;
        }
        if (op==PHASE) continue; // Registers carry over, so the boundary means nothing here
        if (op==DCL) {
            const uint32_t usage=next(), t=next();
            const Register r=reg(t);
            if (r.kind==SAMPLER) p.samplers[r.index]=usage>>27&15;
            else {
                p.declarations.push_back({int(usage&31),int(usage>>16&15),r,int(t>>16&15)});
                if (r.kind==MISC) (r.index ? p.readsFace : p.readsPlace)=true;
            }
        } else if (op==DEF) {
            auto &v=p.floats[reg(next()).index];
            for (auto &x : v) { const uint32_t bits=next(); memcpy(&x,&bits,4); }
        } else if (op==DEFI) {
            auto &v=p.integers[reg(next()).index];
            for (auto &x : v) x=int(next());
        } else if (op==DEFB) {
            const int index=reg(next()).index;
            p.flags[index]=next();
        } else if (op==LABELOP) body=&p.routines[source().reg.index];
        else if (op==RET) body=&p.main;
        else {
            if (!(op<=DEFI || (op>=TEXCOORD && op<=BREAKP && op!=75))) return "unknown instruction "+std::to_string(op);
            size_t count=token>>24&15;
            if (p.major<2) {
                // Operands have the top bit set and the next instruction does not.
                count=0;
                while (at+count<size && code[at+count]>>31) count++;
            }
            if (count>size-at) return "cut instruction";
            const size_t end=at+count;
            Instruction i;
            i.op=op;
            i.compare=token>>16&7;
            i.projected=p.major>=2 && op==TEX && (token>>16&3)==1;
            i.biased=p.major>=2 && op==TEX && (token>>16&3)==2;
            i.paired=token&1u<<30;
            if (hasTarget(op) && at<end) { i.stores=true; i.to=target(); }
            if ((token&1u<<28) && at<end) { i.predicated=true; i.predicate=source(); }
            while (at<end) i.from.push_back(source());
            if (at!=end) return "operands run into the next instruction";
            static const std::map<int,size_t> needs={{NOP,0},{ADD,2},{SUB,2},{MAD,3},{MUL,2},{DP3,2},{DP4,2},{MIN,2},{MAX,2},{SLT,2},{SGE,2},{DST,2},
                {LRP,3},{M4X4,2},{M4X3,2},{M3X4,2},{M3X3,2},{M3X2,2},{CALLNZ,2},{LOOPOP,2},{ENDLOOP,0},{POW,2},{CRS,2},{ENDREP,0},{IFC,2},{ELSE,0},
                {ENDIF,0},{BREAK,0},{BREAKC,2},{TEXKILL,0},{TEXM3X3SPEC,2},{CND,3},{TEXDEPTH,0},{CMP,3},{BEM,2},{DP2ADD,3},{TEXLDD,4},{SETP,2},{TEXLDL,2}};
            auto need=needs.find(op);
            size_t least=need==needs.end() ? 1 : need->second;
            if (op==TEXCOORD) least=p.minor==4 && p.major==1 ? 1 : 0;
            if (op==TEX) least=p.major>=2 ? 2 : p.minor==4 ? 1 : 0;
            if (p.major==1 && (op==TEXLDL || op==TEXLDD)) return "instruction of a later shader model";
            if (p.major>=2 && (op==TEX || op==TEXLDL || op==TEXLDD) && (i.from.size()<2 || i.from[1].reg.kind!=SAMPLER)) return "texture read without a sampler";
            if (i.from.size()<least || (hasTarget(op) && !i.stores)) return "missing operands";
            body->push_back(std::move(i));
        }
        if (cut) return "cut instruction";
        if (!wrong.empty()) return wrong;
    }
    p.length=at;

    auto samples=[](int op) {
        return op==TEX || op==TEXBEM || op==TEXBEML || op==TEXM3X2TEX || op==TEXM3X3TEX || op==TEXM3X3SPEC || op==TEXM3X3VSPEC ||
               op==TEXREG2AR || op==TEXREG2GB || op==TEXREG2RGB || op==TEXDP3TEX;
    };
    p.each([&](const Instruction &i) {
        if (p.major==1 && samples(i.op)) p.samplers.insert({i.to.reg.index,2}); // The stage is implied
        if (p.major>=2 && (i.op==TEX || i.op==TEXLDL || i.op==TEXLDD)) p.samplers.insert({i.from[1].reg.index,2});
        if (i.op==TEXDEPTH || i.op==TEXM3X2DEPTH || (i.stores && i.to.reg.kind==DEPTHOUT)) p.writesDepth=true;
        if (p.major>=2 && i.stores && i.to.reg.kind==COLOROUT) p.colors|=1<<i.to.reg.index;
        const int rows=i.op==M4X4 || i.op==M3X4 ? 4 : i.op==M4X3 || i.op==M3X3 ? 3 : i.op==M3X2 ? 2 : 1;
        for (size_t n=0;n<i.from.size();n++) {
            const auto &s=i.from[n];
            if (s.reg.kind==UNIFORM) {
                if (s.relative) p.relative=true;
                p.constants=std::max(p.constants,s.reg.index+(n==1 ? rows : 1));
            }
            if (s.reg.kind==INPUT && s.relative) p.relativeInputs=true;
            if (s.reg.kind==CONSTINT && !p.integers.count(s.reg.index)) p.usesIntegers=true;
            if (s.reg.kind==CONSTBOOL && !p.flags.count(s.reg.index)) p.usesFlags=true;
        }
    });
    const int most=p.vertex ? 8192 : p.major==3 ? 224 : p.major==2 ? 32 : 8;
    if (p.constants>most) return "constant beyond the last register";
    if (p.relative) p.constants=p.vertex && !p.processor() ? std::max(p.constants,256) : most;
    for (auto &s : p.samplers) if (s.first>15) return "sampler beyond the last register";
    return "";
}

// A value that passes from the vertex to the pixel stage.
struct Semantic {
    int usage, index;
    bool operator<(const Semantic &o) const { return usage!=o.usage ? usage<o.usage : index<o.index; }
    std::string name() const { return "v"+std::to_string(usage)+"_"+std::to_string(index); }
};
static inline std::set<Semantic> readsOf(const Program &p) {
    std::set<Semantic> list;
    auto note=[&](const Register &r) {
        if (r.kind==INPUT && p.major<3) list.insert({USAGE_COLOR,r.index});
        if (r.kind==ADDR && r.index<8) list.insert({USAGE_TEXCOORD,r.index});
        if (r.kind==INPUT && p.major==3) {
            for (auto &d : p.declarations) if (d.reg.kind==INPUT && d.reg.index==r.index) return;
            list.insert({USAGE_COLOR,r.index});
        }
    };
    p.each([&](const Instruction &i) {
        if (i.stores) note(i.to.reg);
        for (auto &s : i.from) note(s.reg);
    });
    if (p.major==3) for (auto &d : p.declarations)
        if (d.reg.kind==INPUT && !(d.usage==USAGE_POSITION && !d.index) && !(d.usage==USAGE_PSIZE && !d.index)) list.insert({d.usage,d.index});
    return list;
}

static inline std::string number(float v) {
    if (std::isnan(v)) return "NAN";
    if (std::isinf(v)) return v<0 ? "-INFINITY" : "INFINITY";
    char s[40];
    snprintf(s,sizeof s,"%.9g",double(v));
    if (!strpbrk(s,".e")) strcat(s,".0");
    return s;
}
static inline std::string text(const std::string &pattern, std::initializer_list<std::string> parts) {
    // Each $1 to $9 becomes that part.
    std::string out;
    for (size_t i=0;i<pattern.size();i++) {
        if (pattern[i]=='$' && i+1<pattern.size()) out+=parts.begin()[pattern[++i]-'1'];
        else out+=pattern[i];
    }
    return out;
}

struct Writer {
    const Program &p;
    std::string out, error;
    std::map<int,std::string> inputs; // Expression for each input register
    std::vector<int> loops; // Number of each open loop, or -1 for one without a counter
    std::string blocks; // What is open: a loop, a repetition, a condition or its other half
    size_t floor=0; // Those that the routine did not open itself
    bool close(const char *kinds) {
        if (blocks.size()<=floor || !strchr(kinds,blocks.back())) { fail("an end without its beginning"); return false; }
        blocks.pop_back();
        return true;
    }
    void leave() { if (blocks.find_first_of("lr",floor)==std::string::npos) fail("a break outside of a loop"); }
    std::vector<int> calls;
    int counters=0;
    explicit Writer(const Program &program) : p(program) {}
    void fail(const std::string &why) { if (error.empty()) error=why; }
    bool first() const { return p.major==1; }
    static std::string lanes(int mask) {
        std::string s;
        for (int i=0;i<4;i++) if (mask>>i&1) s+="xyzw"[i];
        return s;
    }
    std::string counter() const {
        for (size_t i=loops.size();i--;) if (loops[i]>=0) return "aL"+std::to_string(loops[i]);
        return "0";
    }

    std::string read(const Register &r) {
        const std::string n=std::to_string(r.index);
        switch (r.kind) {
            case TEMP: return "r["+n+"]";
            case UNIFORM:
                if (p.floats.count(r.index)) return "c"+n;
                // Old pixel hardware kept constants between -1 and 1.
                return !p.vertex && first() ? "clamp(k["+n+"],-1.0,1.0)" : "k["+n+"]";
            case INPUT: {
                auto found=inputs.find(r.index);
                return found!=inputs.end() ? found->second : p.vertex ? "float4(0.0)" : "in."+Semantic{USAGE_COLOR,r.index}.name();
            }
            case ADDR: return p.vertex ? "float4(a)" : first() ? "t["+n+"]" : "in."+Semantic{USAGE_TEXCOORD,r.index}.name();
            case LOOP: return "float4("+counter()+")";
            case CONSTINT: return p.integers.count(r.index) ? "float4(i"+n+")" : "float4(ki["+n+"])";
            case CONSTBOOL: return p.flags.count(r.index) ? "float4(float(b"+n+"))" : "float4(float((kb["+std::to_string(r.index/32)+"]>>"+std::to_string(r.index%32)+"u)&1u))";
            case PREDICATE: return "float4(p0)";
            case COLOROUT: return "oC["+n+"]";
            case LABEL: return "0";
            // Direct3D counts whole pixels and Metal gives their centers.
            case MISC: return r.index ? "float4(face)" : "float4(in.position.xy-0.5,in.position.zw)";
            default: fail("read of register type "+std::to_string(r.kind)); return "float4(0.0)";
        }
    }
    static std::string swizzle(const std::string &s, const std::array<int,4> &l) {
        if (l==std::array<int,4>{0,1,2,3}) return s;
        std::string out="("+s+").";
        for (int i : l) out+="xyzw"[i];
        return out;
    }
    // The number that a relative address adds.
    std::string chosen(const Register &by, int lane) { return by.kind==LOOP ? counter() : std::string("a.")+"xyzw"[lane]; }
    std::string load(const Source &s) {
        std::string v;
        if (s.relative) {
            const std::string at=chosen(s.by,s.byLane)+"+"+std::to_string(s.reg.index);
            if (s.reg.kind==UNIFORM) v="constantAt("+at+",k)";
            else if (s.reg.kind==INPUT) v="given[clamp("+at+",0,15)]";
            else { fail("relative read of register type "+std::to_string(s.reg.kind)); return "float4(0.0)"; }
        } else v=read(s.reg);
        v=swizzle(v,s.lanes);
        switch (s.modifier) {
            case 0: return v;
            case 1: return "(-"+v+")";
            case 2: return "("+v+"-0.5)";
            case 3: return "(0.5-"+v+")";
            case 4: return "(2.0*"+v+"-1.0)";
            case 5: return "(1.0-2.0*"+v+")";
            case 6: return "(1.0-"+v+")";
            case 7: return "(2.0*"+v+")";
            case 8: return "(-2.0*"+v+")";
            case 9: return "("+v+"/("+v+").z)";
            case 10: return "("+v+"/("+v+").w)";
            case 11: return "abs("+v+")";
            case 12: return "(-abs("+v+"))";
            default: return "float4(!bool4("+v+"))";
        }
    }
    std::string write(const Register &r) {
        const std::string n=std::to_string(r.index);
        switch (r.kind) {
            case TEMP: return "r["+n+"]";
            case RASTOUT: return r.index==0 ? "oPos" : r.index==1 ? "oFog" : "oPts";
            case ATTROUT: return "oD["+n+"]";
            case OUTPUT: return "o["+n+"]";
            case ADDR: return "t["+n+"]";
            case COLOROUT: return "oC["+n+"]";
            case DEPTHOUT: return "oDepth";
            default: fail("write to register type "+std::to_string(r.kind)); return "r[0]";
        }
    }
    static std::string condition(const Source &s, int mask) {
        std::string l;
        for (int i=0;i<4;i++) if (mask>>i&1) l+="xyzw"[s.lanes[i]];
        return std::string(s.modifier==13 ? "!" : "")+"p0."+l;
    }
    void put(const std::string &to, int mask, const std::string &value, const Instruction &i) {
        if (!mask) return;
        const std::string l=lanes(mask), left=mask==15 ? to : to+"."+l, right=mask==15 ? value : "("+value+")."+l;
        if (i.predicated) out+=text("$1 = select($1,$2,$3);\n",{left,right,condition(i.predicate,mask)});
        else out+=left+" = "+right+";\n";
    }
    void store(const Instruction &i, std::string value) {
        const Target &d=i.to;
        if (d.shift) value="("+value+"*"+number(std::ldexp(1.0f,d.shift))+")";
        if (d.saturate) value="saturate("+value+")";
        put(d.relative ? "o[clamp("+chosen(d.by,d.byLane)+"+"+std::to_string(d.reg.index)+",0,11)]" : write(d.reg),d.mask,value,i);
    }

    // Coordinates have two lanes for flat textures and three for the others.
    std::string sample(int index, const std::string &at, const std::string &level="", const std::string &bias="") {
        const std::string n=std::to_string(index);
        auto type=p.samplers.find(index);
        const bool deep=type!=p.samplers.end() && (type->second==3 || type->second==4);
        const std::string rest=!level.empty() ? level : p.vertex ? "level(0.0)" : "bias(c.bias["+n+"]"+(bias.empty() ? "" : "+"+bias)+")";
        // A shadow map compares its depth with the third value.
        const bool shadow=type!=p.samplers.end() && type->second==5;
        auto by=[&](const char *sampler) {
            if (shadow) return "float4(x"+n+".sample_compare("+sampler+n+",("+at+").xy,saturate(("+at+").z),"+rest+"))";
            return "x"+n+".sample("+sampler+n+",("+at+")."+(deep ? "xyz" : "xy")+","+rest+")";
        };
        if (!p.bordered.count(index)) return by("s");
        const std::string color="l.borders["+std::to_string(index+(p.vertex ? 16 : 0))+"]";
        return "edged("+by("s")+","+by("e")+","+(shadow ? "float4(step(saturate(("+at+").z),"+color+".r))" : color)+")";
    }
    std::string rows(const Instruction &i, const std::string &v, int across, int down) {
        std::string s="float4(";
        for (int n=0;n<4;n++) {
            if (n) s+=",";
            if (n>=down) { s+="0.0"; continue; }
            Source row=i.from[1];
            row.reg.index+=n;
            s+=text(across==3 ? "dot(($1).xyz,($2).xyz)" : "dot($1,$2)",{v,load(row)});
        }
        return s+")";
    }
    void routine(int label) {
        auto found=p.routines.find(label);
        for (int c : calls) if (c==label) return fail("recursive call");
        if (found==p.routines.end()) return fail("call of a missing routine");
        // Routines are written where they are called, and calls inside of them can multiply.
        if (out.size()>4u<<20) return fail("too many calls");
        const size_t outside=floor;
        floor=blocks.size();
        calls.push_back(label);
        for (auto &i : found->second) instruction(i);
        calls.pop_back();
        if (blocks.size()!=floor) fail("a routine that leaves something open");
        blocks.resize(std::min(blocks.size(),floor));
        floor=outside;
    }
    void instruction(const Instruction &i) {
        static const char *const compares[]={"==",">","==",">=","<","!=","<=","=="};
        const std::string compare=compares[i.compare];
        std::string s[4];
        for (size_t n=0;n<i.from.size() && n<4;n++)
            if (i.from[n].reg.kind!=SAMPLER && !(i.op==LOOPOP && n==0)) s[n]=load(i.from[n]);
        const Register to=i.to.reg;
        const std::string n=std::to_string(to.index);
        const std::string own=!p.vertex && i.op>=TEXCOORD && i.stores && first() ? read(to) : "";
        // A row of the matrix that the texm3x instructions build, from this register's coordinate.
        const std::string dot=text("dot(($1).xyz,($2).xyz)",{own,s[0]});
        auto before=[&](int back) { return "t["+std::to_string(std::max(to.index-back,0))+"].x"; };
        std::string v;
        switch (i.op) {
            case NOP: return;
            case MOV: v=s[0]; break;
            case ADD: v=text("($1+$2)",{s[0],s[1]}); break;
            case SUB: v=text("($1-$2)",{s[0],s[1]}); break;
            case MUL: v=text("($1*$2)",{s[0],s[1]}); break;
            case MAD: v=text("fma($1,$2,$3)",{s[0],s[1],s[2]}); break;
            case DP3: v=text("float4(dot(($1).xyz,($2).xyz))",{s[0],s[1]}); break;
            case DP4: v=text("float4(dot($1,$2))",{s[0],s[1]}); break;
            // Scalar instructions read the last lane of their swizzle.
            case RCP: v=text("float4(1.0/($1).w)",{s[0]}); break;
            case RSQ: v=text("float4(rsqrt(abs(($1).w)))",{s[0]}); break;
            case MIN: v=text("min($1,$2)",{s[0],s[1]}); break;
            case MAX: v=text("max($1,$2)",{s[0],s[1]}); break;
            case SLT: v=text("(1.0-step($2,$1))",{s[0],s[1]}); break;
            case SGE: v=text("step($2,$1)",{s[0],s[1]}); break;
            case EXPP: if (p.vertex && first()) { v=text("float4(exp2(floor(($1).w)),fract(($1).w),exp2(($1).w),1.0)",{s[0]}); break; }
                [[fallthrough]];
            case EXP: v=text("float4(exp2(($1).w))",{s[0]}); break;
            case LOG: case LOGP: v=text("float4(log2(abs(($1).w)))",{s[0]}); break;
            case LIT: v=text("float4(1.0,max(($1).x,0.0),(($1).x>0.0 && ($1).y>0.0) ? pow(($1).y,clamp(($1).w,-127.9961,127.9961)) : 0.0,1.0)",{s[0]}); break;
            case DST: v=text("float4(1.0,($1).y*($2).y,($1).z,($2).w)",{s[0],s[1]}); break;
            case LRP: v=text("mix($3,$2,$1)",{s[0],s[1],s[2]}); break;
            case FRC: v=text("fract($1)",{s[0]}); break;
            case M4X4: v=rows(i,s[0],4,4); break;
            case M4X3: v=rows(i,s[0],4,3); break;
            case M3X4: v=rows(i,s[0],3,4); break;
            case M3X3: v=rows(i,s[0],3,3); break;
            case M3X2: v=rows(i,s[0],3,2); break;
            case POW: v=text("float4(pow(abs(($1).x),($2).x))",{s[0],s[1]}); break;
            case CRS: v=text("float4(cross(($1).xyz,($2).xyz),0.0)",{s[0],s[1]}); break;
            case SGN: v=text("sign($1)",{s[0]}); break;
            case ABS: v=text("abs($1)",{s[0]}); break;
            // A vector without a length comes back unchanged.
            case NRM: v=text("(dot(($1).xyz,($1).xyz)==0.0 ? ($1) : ($1)*rsqrt(dot(($1).xyz,($1).xyz)))",{s[0]}); break;
            case SINCOS: v=text("float4(cos(($1).x),sin(($1).x),0.0,0.0)",{s[0]}); break;
            case CMP: v=text("select($3,$2,$1>=float4(0.0))",{s[0],s[1],s[2]}); break;
            case CND:
                if (first() && p.minor==4) v=text("select($3,$2,$1>float4(0.5))",{s[0],s[1],s[2]});
                else if (i.paired && i.to.mask!=8) v=s[1];
                else v=text("select($3,$2,bool4(($1).x>0.5))",{s[0],s[1],s[2]});
                break;
            case DP2ADD: v=text("float4(dot(($1).xy,($2).xy)+($3).x)",{s[0],s[1],s[2]}); break;
            case DSX: v="dfdx("+s[0]+")"; break;
            case DSY: v="dfdy("+s[0]+")"; break;

            case TEXCOORD: v=p.minor==4 ? s[0] : "float4(saturate("+own+").xyz,1.0)"; break;
            case TEX:
                if (first()) {
                    auto by=p.divides.find(to.index);
                    v=sample(to.index,p.minor==4 ? s[0] : by==p.divides.end() ? own : "("+own+"/"+own+"."+by->second+")");
                }
                else v=swizzle(sample(i.from[1].reg.index,i.projected ? text("(($1)/($1).w)",{s[0]}) : s[0],"",i.biased ? "("+s[0]+").w" : ""),i.from[1].lanes);
                break;
            case TEXLDL: {
                const std::string at=std::to_string(i.from[1].reg.index);
                v=swizzle(sample(i.from[1].reg.index,s[0],"level(("+s[0]+").w"+(p.vertex ? "" : "+c.bias["+at+"]")+")"),i.from[1].lanes);
                break;
            }
            case TEXLDD: {
                const int at=i.from[1].reg.index;
                auto known=p.samplers.find(at);
                const int type=known!=p.samplers.end() ? known->second : 2;
                v=swizzle(sample(at,s[0],text(type==3 ? "gradientcube(($1).xyz*$3,($2).xyz*$3)" : type==4 ? "gradient3d(($1).xyz*$3,($2).xyz*$3)" :
                                              "gradient2d(($1).xy*$3,($2).xy*$3)",{s[2],s[3],"exp2(c.bias["+std::to_string(at)+"])"})),i.from[1].lanes);
                break;
            }
            case TEXKILL: {
                const std::string l=p.major>=2 ? lanes(i.to.mask) : "xyz";
                if (!l.empty()) out+="if (any(("+(p.major>=2 || p.minor==4 ? read(to) : own)+")."+l+"<0.0)) discard_fragment();\n";
                return;
            }
            // The matrix of the stage moves the coordinate by what an earlier stage sampled.
            case TEXBEM: case TEXBEML:
                store(i,sample(to.index,text("float4(($1).xy+($2).x*c.bump[$3].xy+($2).y*c.bump[$3].zw,($1).zw)",{own,s[0],n})));
                if (i.op==TEXBEML) out+=text("t[$1] *= saturate(($2).z*c.light[$1].x+c.light[$1].y);\n",{n,s[0]});
                return;
            case BEM: v=text("float4(($1).xy+($2).x*c.bump[$3].xy+($2).y*c.bump[$3].zw,0.0,0.0)",{s[0],s[1],n}); break;
            case TEXM3X2PAD: case TEXM3X3PAD: v="float4("+dot+",0.0,0.0,0.0)"; break;
            case TEXM3X2TEX: v=sample(to.index,"float4("+before(1)+","+dot+",0.0,0.0)"); break;
            case TEXM3X3: v="float4("+before(2)+","+before(1)+","+dot+",1.0)"; break;
            case TEXM3X3TEX: v=sample(to.index,"float4("+before(2)+","+before(1)+","+dot+",0.0)"); break;
            case TEXM3X3SPEC: case TEXM3X3VSPEC: {
                auto coordinate=[&](int back) { return "in."+Semantic{USAGE_TEXCOORD,std::max(to.index-back,0)}.name()+".w"; };
                const std::string eye=i.op==TEXM3X3SPEC ? "("+s[1]+").xyz" : "float3("+coordinate(2)+","+coordinate(1)+","+coordinate(0)+")";
                v=sample(to.index,text("float4(mirrored(float3($1,$2,$3),$4),0.0)",{before(2),before(1),dot,eye}));
                break;
            }
            case TEXREG2AR: v=sample(to.index,text("float4(($1).w,($1).x,0.0,0.0)",{s[0]})); break;
            case TEXREG2GB: v=sample(to.index,text("float4(($1).y,($1).z,0.0,0.0)",{s[0]})); break;
            case TEXREG2RGB: v=sample(to.index,s[0]); break;
            case TEXDP3: v="float4("+dot+")"; break;
            case TEXDP3TEX: v=sample(to.index,"float4("+dot+",0.0,0.0,0.0)"); break;
            case TEXM3X2DEPTH: out+=text("oDepth = float4($2!=0.0 ? saturate($1/$2) : 1.0);\n",{before(1),dot}); return;
            case TEXDEPTH: out+=text("oDepth = float4(saturate($1.x/min($1.y,1.0)));\n",{read(to)}); return;

            case IF: blocks+='i'; out+="if (("+s[0]+").x!=0.0) {\n"; return;
            case IFC: blocks+='i'; out+=text("if (($1).x$2($3).x) {\n",{s[0],compare,s[1]}); return;
            case ELSE: if (close("i")) { blocks+='e'; out+="} else {\n"; } return;
            case ENDIF: if (close("ie")) out+="}\n"; return;
            case LOOPOP: {
                const std::string k=std::to_string(counters);
                blocks+='l';
                loops.push_back(counters++);
                out+=text("for (int aL$1 = int(($2).y), left$1 = int(($2).x); left$1-->0; aL$1 += int(($2).z)) {\n",{k,s[1]});
                return;
            }
            case REP: {
                const std::string k=std::to_string(counters++);
                blocks+='r';
                loops.push_back(-1);
                out+=text("for (int left$1 = int(($2).x); left$1-->0;) {\n",{k,s[0]});
                return;
            }
            case ENDLOOP: case ENDREP:
                if (!close(i.op==ENDLOOP ? "l" : "r")) return;
                loops.pop_back();
                out+="}\n";
                return;
            case BREAK: leave(); out+="break;\n"; return;
            case BREAKC: leave(); out+=text("if (($1).x$2($3).x) break;\n",{s[0],compare,s[1]}); return;
            case BREAKP: leave(); out+="if (("+s[0]+").x!=0.0) break;\n"; return;
            case SETP: put("p0",i.to.mask,text("($1$2$3)",{s[0],compare,s[1]}),i); return;
            case CALL: routine(i.from[0].reg.index); return;
            case CALLNZ:
                out+="if (("+s[1]+").x!=0.0) {\n";
                routine(i.from[0].reg.index);
                out+="}\n";
                return;
            case MOVA: put("a",i.to.mask,"int4(round("+s[0]+"))",i); return;
            default: return fail("instruction "+std::to_string(i.op));
        }
        // Without mova, a plain mov into the address register rounds down.
        if (p.vertex && to.kind==ADDR) put("a",i.to.mask,"int4(floor("+v+"))",i);
        else store(i,v);
    }
    // Registers, constants defined in the shader, and the instructions.
    void body() {
        out+="float4 r[32] = {};\nint4 a = int4(0);\nbool4 p0 = bool4(false);\n";
        for (auto &d : p.floats) {
            out+="const float4 c"+std::to_string(d.first)+" = float4(";
            for (int i=0;i<4;i++) out+=(i ? "," : "")+number(!p.vertex && first() ? std::min(std::max(d.second[i],-1.0f),1.0f) : d.second[i]);
            out+=");\n";
        }
        for (auto &d : p.integers) {
            out+="const int4 i"+std::to_string(d.first)+" = int4(";
            for (int i=0;i<4;i++) out+=(i ? "," : "")+std::to_string(d.second[i]);
            out+=");\n";
        }
        for (auto &d : p.flags) out+="const bool b"+std::to_string(d.first)+(d.second ? " = true;\n" : " = false;\n");
        if (p.relativeInputs) {
            out+="const float4 given[16] = {";
            for (int i=0;i<16;i++) {
                auto found=inputs.find(i);
                out+=(i ? "," : "")+(found!=inputs.end() ? found->second : std::string("float4(0.0)"));
            }
            out+="};\n";
        }
        for (auto &i : main()) instruction(i);
        if (!blocks.empty()) fail("a block without an end");
    }
    const std::vector<Instruction> &main() const { return p.main; }
};

// A relative read has to find constants that the shader defines itself.
static inline std::string constantAt(const Program &p) {
    if (!p.relative) return "";
    std::string s="static float4 constantAt(int i, constant float4 *k) {\nswitch (i) {\n";
    for (auto &d : p.floats) {
        s+="case "+std::to_string(d.first)+": return float4(";
        for (int i=0;i<4;i++) s+=(i ? "," : "")+number(d.second[i]);
        s+=");\n";
    }
    return s+"default: return k[clamp(i,0,"+std::to_string(p.constants-1)+")];\n}\n}\n";
}

// The vertex stage up to the point where every output has its value. valueOf then gives the
// expression for something the pixel stage reads.
static inline std::string vertexBody(const Program &p, const std::map<int,std::string> &inputs, std::string &error) {
    Writer w(p);
    w.inputs=inputs;
    w.out="float4 oPos = float4(0.0), oFog = float4(1.0), oPts = float4(c.pointSize);\nfloat4 oD[2] = {float4(1.0),float4(0.0)}, o[12] = {};\n";
    w.body();
    if (p.major==3) for (auto &d : p.declarations) {
        if (d.reg.kind!=OUTPUT) continue;
        const std::string from="o["+std::to_string(d.reg.index)+"]", lane=Writer::lanes(d.mask).substr(0,1);
        if (d.usage==USAGE_POSITION && !d.index) w.out+="oPos = "+from+";\n";
        if (d.usage==USAGE_PSIZE && !d.index && !lane.empty()) w.out+="oPts = float4("+from+"."+lane+");\n";
    }
    error=w.error;
    return w.out;
}
static inline std::string valueOf(const Program &p, const Semantic &s) {
    if (s.usage==USAGE_FOG && !s.index && p.major<3) {
        // A shader that writes no fog leaves it to the alpha of the second color.
        bool writes=false;
        p.each([&](const Instruction &i) { writes|=i.stores && i.to.reg.kind==RASTOUT && i.to.reg.index==1; });
        return writes ? "oFog" : "float4(saturate(oD[1]).w)";
    }
    const std::string n=std::to_string(s.index), missing=s.usage==USAGE_COLOR && !s.index ? "float4(1.0)" : "float4(0.0)";
    if (p.major<3) {
        if (s.usage==USAGE_COLOR && s.index<2) return "saturate(oD["+n+"])";
        return s.usage==USAGE_TEXCOORD && s.index<8 ? "o["+n+"]" : missing;
    }
    for (auto &d : p.declarations) {
        if (d.reg.kind!=OUTPUT || d.usage!=s.usage || d.index!=s.index) continue;
        const std::string from="o["+std::to_string(d.reg.index)+"]";
        bool shared=false;
        for (auto &e : p.declarations) shared|=e.reg.kind==OUTPUT && e.reg.index==d.reg.index && (e.usage!=d.usage || e.index!=d.index);
        if (!shared) return from;
        std::string v="float4(";
        for (int i=0;i<4;i++) v+=std::string(i ? "," : "")+(d.mask>>i&1 ? from+"."+"xyzw"[i] : "0.0");
        return v+")";
    }
    return missing;
}
// The pixel stage up to its color in oC[0].
static inline std::string pixelBody(const Program &p, std::string &error) {
    Writer w(p);
    w.out="float4 oC[4] = {}, oDepth = float4(0.0);\n(void)oDepth;\n";
    if (p.major==1) {
        w.out+="float4 t[8] = {};\n";
        for (auto &s : readsOf(p)) if (s.usage==USAGE_TEXCOORD) w.out+="t["+std::to_string(s.index)+"] = in."+s.name()+";\n";
    }
    if (p.major==3) for (int r=0;r<16;r++) {
        // Several values can share a register, each in its own lanes.
        std::string v="float4(";
        int uses=0;
        const Declaration *only=nullptr;
        auto name=[&](const Declaration &d) {
            return d.usage==USAGE_POSITION && !d.index ? std::string("in.position") :
                   d.usage==USAGE_PSIZE && !d.index ? std::string("float4(0.0)") : "in."+Semantic{d.usage,d.index}.name();
        };
        for (auto &d : p.declarations) if (d.reg.kind==INPUT && d.reg.index==r) { only=&d; uses++; }
        if (!uses) continue;
        for (int i=0;i<4;i++) {
            const Declaration *from=only;
            for (auto &d : p.declarations) if (d.reg.kind==INPUT && d.reg.index==r && (d.mask>>i&1)) { from=&d; break; }
            v+=std::string(i ? "," : "")+name(*from)+"."+"xyzw"[i];
        }
        w.inputs[r]=uses==1 ? name(*only) : v+")";
    }
    w.body();
    if (p.major==1) w.out+="oC[0] = r[0];\n";
    error=w.error;
    return w.out;
}
}
