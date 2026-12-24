#pragma once
// Turns the combine units, the chroma key and fog into a pixel shader of Direct3D 9.
#include <cstdint>
#include <vector>
#include "values.h"

// All that decides about the code. Compared as bytes, so it has no gaps.
struct ShaderKey {
    struct Unit { uint8_t function, factor, alphaFunction, alphaFactor, invert, alphaInvert, trilinear, spare; } units[TMUS];
    uint8_t function, factor, local, other, invert, alphaFunction, alphaFactor, alphaLocal, alphaOther, alphaInvert;
    uint8_t chroma, lit, fog, multiply, add, held; // held: which results of the bias against the stored depth pass, 1 less, 2 equal, 4 greater
};
static_assert(sizeof(ShaderKey)==32);
// Registers of constants that the drawing code fills in
enum { C_COLOR, C_FOG, C_CHROMA, C_SCALE, C_DETAIL0, C_DETAIL1, C_LOD0, C_LOD1, C_DEPTH, C_COUNT, C_NUMBERS=16, C_MORE };
// Coordinates: 0 is the color, 1 has 1/w and depth, 2 and 3 belong to the texture units, 4 is the place in the picture.

inline bool usesOther(int function,int factor) {
    return (function>=FN_OTHER && function<=FN_DIFFERENCE_ADD_ALPHA) || (function>FN_LOCAL_ALPHA && (factor&7)==BY_OTHER_ALPHA);
}
inline bool usesTexture(const ShaderKey &k) {
    const auto reads=[](int function,int factor) { return function>FN_LOCAL_ALPHA && ((factor&7)==BY_TEXTURE_ALPHA || (factor&7)==BY_TEXTURE_COLOR); };
    const bool alpha=usesOther(k.alphaFunction,k.alphaFactor) || (k.function>FN_LOCAL_ALPHA && (k.factor&7)==BY_OTHER_ALPHA);
    return (k.other==OTHER_TEXTURE && (usesOther(k.function,0) || k.chroma)) || (k.alphaOther==OTHER_TEXTURE && alpha) ||
           reads(k.function,k.factor) || reads(k.alphaFunction,k.alphaFactor) || k.lit;
}
inline bool usesSecond(const ShaderKey &k) {
    auto &u=k.units[0];
    return usesTexture(k) && (usesOther(u.function,u.factor) || usesOther(u.alphaFunction,u.alphaFactor));
}

class ShaderWriter {
    enum { MOV=1, ADD, SUB, MAD, MUL, RCP, DP3=8, MIN=10, MAX, EXP=14, LOG, LRP=18, FRC, KILL=65, TEX=66, DEF=81, CMP=88, DP2ADD=90, DSX, DSY };
    struct From { uint32_t token; };
    struct To { uint32_t token; };
    std::vector<uint32_t> code{0xffff0200};
    static uint32_t place(int kind,int index) { return 0x80000000u|uint32_t(kind&7)<<28|uint32_t(kind>>3)<<11|uint32_t(index); }
    static constexpr int ALL=0xe4;
    static From temp(int i,int lanes=ALL) { return {place(0,i)|uint32_t(lanes)<<16}; }
    static From number(int i,int lanes=ALL) { return {place(2,i)|uint32_t(lanes)<<16}; }
    static From input(int i,int lanes=ALL) { return {place(3,i)|uint32_t(lanes)<<16}; }
    static From one(From f,int lane) { return {(f.token & ~0xff0000u)|uint32_t(lane*0x55)<<16}; }
    static From minus(From f) { return {f.token|1u<<24}; }
    static To to(int i,int mask=15,bool clamp=false) { return {place(0,i)|uint32_t(mask)<<16|(clamp ? 1u<<20 : 0)}; }
    void put(int op,To target,std::initializer_list<From> from) {
        code.push_back(uint32_t(op)|uint32_t(from.size()+1)<<24);
        code.push_back(target.token);
        for (auto &f : from) code.push_back(f.token);
    }
    void define(int i,float a,float b,float c,float d) {
        const float v[]={a,b,c,d};
        code.push_back(DEF|5u<<24);
        code.push_back(place(2,i)|15u<<16);
        for (float f : v) { uint32_t bits; __builtin_memcpy(&bits,&f,4); code.push_back(bits); }
    }
    static From zero() { return number(C_NUMBERS,0); }
    static From whole() { return number(C_NUMBERS,0x55); }
    static From half() { return number(C_NUMBERS,0xaa); }
    // Temporary registers
    enum { UNIT0, UNIT1, COLOR, RESULT, LOCAL, FACTOR, WORK, PLACE, SCALED, LOD, MORE, OTHER };

    // factor times (other minus local) plus local or its alpha, or a part of that. Clamped as in the chips.
    void combine(int target,int mask,int function,From factor,bool turned,bool full,From local,From localAlpha,From other,bool invert) {
        const To w=to(WORK,mask);
        From f=factor;
        if (full) f=turned ? whole() : zero();
        else if (turned) { put(SUB,to(FACTOR,mask),{whole(),factor}); f=temp(FACTOR); }
        if (function>=FN_DIFFERENCE && function<=FN_DIFFERENCE_ADD_ALPHA) { put(SUB,w,{other,local}); other=temp(WORK); }
        switch (function) {
            case FN_LOCAL: put(MOV,w,{local}); break;
            case FN_LOCAL_ALPHA: put(MOV,w,{localAlpha}); break;
            case FN_OTHER: case FN_DIFFERENCE: put(MUL,w,{f,other}); break;
            case FN_OTHER_ADD_LOCAL: case FN_BLEND: put(MAD,w,{f,other,local}); break;
            case FN_OTHER_ADD_ALPHA: case FN_DIFFERENCE_ADD_ALPHA: put(MAD,w,{f,other,localAlpha}); break;
            case FN_BLEND_LOCAL: put(MAD,w,{f,minus(local),local}); break;
            case FN_MINUS_LOCAL_ADD_ALPHA: put(MAD,w,{f,minus(local),localAlpha}); break;
            default: put(MOV,w,{zero()});
        }
        // The result is limited first and turned around then.
        put(MOV,to(target,mask,true),{temp(WORK)});
        if (invert) put(SUB,to(target,mask),{whole(),temp(target)});
    }
    void unit(const ShaderKey::Unit &u,int n,bool chained) {
        const auto has=[&](int factor) { return (u.function>FN_LOCAL_ALPHA && (u.factor&7)==factor) || (u.alphaFunction>FN_LOCAL_ALPHA && (u.alphaFactor&7)==factor); };
        const bool detail=has(BY_DETAIL), level=has(BY_LOD);
        // Coordinates arrive divided by w, in 256 steps along the longer side.
        put(RCP,to(PLACE,8),{input(2+n,0xaa)});
        put(MUL,to(PLACE,3),{input(2+n),temp(PLACE,0xff)});
        put(MUL,to(SCALED,3),{temp(PLACE),number(C_SCALE,n ? 0xfe : 0xf4)});
        if (detail || level) {
            put(DSX,to(LOD,3),{temp(PLACE)});
            put(DSY,to(MORE,3),{temp(PLACE)});
            put(DP2ADD,to(LOD,4),{temp(LOD),temp(LOD),zero()});
            put(DP2ADD,to(MORE,4),{temp(MORE),temp(MORE),zero()});
            put(MAX,to(LOD,1),{temp(LOD,0xaa),temp(MORE,0xaa)});
            put(LOG,to(LOD,1),{temp(LOD,0)});
            put(MUL,to(LOD,1),{temp(LOD,0),half()});
        }
        if (detail) { // Into y
            const From d=number(C_DETAIL0+n);
            put(SUB,to(LOD,2),{one(d,0),temp(LOD,0)});
            put(MUL,to(LOD,2,true),{temp(LOD,0x55),one(d,1)});
            put(MIN,to(LOD,2),{temp(LOD,0x55),one(d,2)});
        }
        if (level) { // Into z
            const From l=number(C_LOD0+n);
            put(ADD,to(LOD,1),{temp(LOD,0),one(l,0)});
            put(MAX,to(LOD,1),{temp(LOD,0),one(l,1)});
            put(MIN,to(LOD,1),{temp(LOD,0),one(l,2)});
            put(FRC,to(LOD,4),{temp(LOD,0)});
            if (u.trilinear) {
                // Levels lie in turn in the two units, so the direction changes with every level.
                put(MUL,to(LOD,8),{temp(LOD,0),half()});
                put(FRC,to(LOD,8),{temp(LOD,0xff)});
                put(SUB,to(LOD,8),{temp(LOD,0xff),half()});
                put(SUB,to(MORE,1),{whole(),temp(LOD,0xaa)});
                put(CMP,to(LOD,4),{temp(LOD,0xff),temp(MORE,0),temp(LOD,0xaa)});
            }
        }
        const From local=temp(LOCAL), alpha=temp(LOCAL,0xff);
        put(TEX,to(LOCAL),{temp(SCALED),{place(10,n)|0xe40000u}});
        const From other=chained ? temp(UNIT1) : zero(), otherAlpha=chained ? temp(UNIT1,0xff) : zero();
        const auto factor=[&](int by,bool color) {
            switch (by&7) {
                case BY_LOCAL: return color ? local : alpha;
                case BY_OTHER_ALPHA: return otherAlpha;
                case BY_LOCAL_ALPHA: return alpha;
                case BY_DETAIL: return temp(LOD,0x55);
                case BY_LOD: return temp(LOD,0xaa);
            }
            return zero();
        };
        combine(n,7,u.function,factor(u.factor,true),u.factor&8,!(u.factor&7),local,alpha,other,u.invert);
        combine(n,8,u.alphaFunction,factor(u.alphaFactor,false),u.alphaFactor&8,!(u.alphaFactor&7),alpha,alpha,otherAlpha,u.alphaInvert);
    }
public:
    std::vector<uint32_t> write(const ShaderKey &k) {
        define(C_NUMBERS,0,1,0.5f,4);
        define(C_MORE,8,-8,1/64.f,0.5f/64);
        const bool textured=usesTexture(k), second=usesSecond(k);
        if (k.held) {
            // Against a copy of the depth buffer, so that another depth can be written
            const From d=number(C_DEPTH);
            put(TEX,to(WORK),{input(4),{place(10,3)|0xe40000u}});
            put(MAD,to(MORE,1),{temp(WORK,0),one(d,2),one(d,1)}); // As far apart as equal ones can be
            put(SUB,to(WORK,2),{one(d,0),temp(WORK,0)});          // Over 0 if greater
            put(SUB,to(PLACE,1),{minus(temp(WORK,0x55)),temp(MORE,0)}); // Less
            put(MAX,to(PLACE,2),{temp(WORK,0x55),minus(temp(WORK,0x55))});
            put(SUB,to(PLACE,2),{temp(MORE,0),temp(PLACE,0x55)});       // Equal
            put(SUB,to(PLACE,4),{temp(WORK,0x55),temp(MORE,0)});        // Greater
            int any=-1;
            for (int i=0;i<3;i++) if (k.held>>i&1) {
                if (any<0) { put(MOV,to(WORK),{temp(PLACE,i*0x55)}); any=i; }
                else put(MAX,to(WORK),{temp(WORK),temp(PLACE,i*0x55)});
            }
            code.push_back(KILL|1u<<24);
            code.push_back(to(WORK).token);
        }
        if (second) unit(k.units[1],1,false);
        if (textured) unit(k.units[0],0,second);
        put(MOV,to(COLOR,15,true),{input(0)});

        const From texture=textured ? temp(UNIT0) : zero(), textureAlpha=textured ? temp(UNIT0,0xff) : zero();
        const From constant=number(C_COLOR), depth=input(1,0x55);
        const From localAlpha=k.alphaLocal==LOCAL_ITERATED ? temp(COLOR,0xff) : k.alphaLocal==LOCAL_DEPTH ? depth : one(constant,3);
        const From otherAlpha=k.alphaOther==OTHER_ITERATED ? temp(COLOR,0xff) : k.alphaOther==OTHER_TEXTURE ? textureAlpha : one(constant,3);
        From local=k.local==LOCAL_ITERATED ? temp(COLOR) : constant;
        const From other=k.other==OTHER_ITERATED ? temp(COLOR) : k.other==OTHER_TEXTURE ? texture : constant;
        if (k.lit) {
            put(SUB,to(WORK,8),{textureAlpha,half()});
            put(CMP,to(LOCAL,7),{temp(WORK,0xff),constant,temp(COLOR)});
            local=temp(LOCAL);
        }
        if (k.chroma) {
            // A pixel goes when the color that enters the unit is the key.
            put(SUB,to(WORK,7),{other,number(C_CHROMA)});
            put(DP3,to(WORK),{temp(WORK),temp(WORK)});
            put(SUB,to(WORK),{temp(WORK),number(C_CHROMA,0xff)});
            code.push_back(KILL|1u<<24);
            code.push_back(to(WORK).token);
        }
        const auto factor=[&](int by,bool color) {
            switch (by&7) {
                case BY_LOCAL: return color ? local : localAlpha;
                case BY_OTHER_ALPHA: return otherAlpha;
                case BY_LOCAL_ALPHA: return localAlpha;
                case BY_TEXTURE_ALPHA: return textureAlpha;
                case BY_TEXTURE_COLOR: return color ? texture : textureAlpha;
            }
            return zero();
        };
        combine(RESULT,7,k.function,factor(k.factor,true),k.factor&8,!(k.factor&7),local,localAlpha,other,k.invert);
        combine(RESULT,8,k.alphaFunction,factor(k.alphaFactor,false),k.alphaFactor&8,!(k.alphaFactor&7),localAlpha,localAlpha,otherAlpha,k.alphaInvert);

        if (k.fog) {
            From amount=k.fog==FOG_ALPHA ? temp(COLOR,0xff) : temp(MORE,0);
            if (k.fog==FOG_Z) put(MOV,to(MORE,1,true),{depth});
            if (k.fog==FOG_TABLE) {
                // Four steps for each doubling of w, evenly spaced in 1/w between them
                put(RCP,to(WORK,1),{input(1,0)});
                put(MAX,to(WORK,1),{temp(WORK,0),whole()});
                put(LOG,to(WORK,2),{temp(WORK,0)});
                put(FRC,to(WORK,4),{temp(WORK,0x55)});
                put(SUB,to(WORK,2),{temp(WORK,0x55),temp(WORK,0xaa)}); // The doublings
                put(EXP,to(WORK,4),{temp(WORK,0x55)});
                put(RCP,to(WORK,8),{temp(WORK,0)});
                put(MUL,to(WORK,8),{temp(WORK,0xff),temp(WORK,0xaa)}); // From 1 down to a half
                put(MAD,to(WORK,1),{temp(WORK,0x55),number(C_NUMBERS,0xff),number(C_MORE,0)});
                put(MAD,to(WORK,1),{temp(WORK,0xff),number(C_MORE,0x55),temp(WORK,0)});
                put(MAD,to(WORK,1),{temp(WORK,0),number(C_MORE,0xaa),number(C_MORE,0xff)});
                put(MOV,to(WORK,2),{half()});
                put(TEX,to(MORE),{temp(WORK),{place(10,2)|0xe40000u}});
            }
            // Two bits leave out the fog's own color or the picture's.
            const From color=k.add ? zero() : number(C_FOG);
            if (k.multiply) put(MUL,to(RESULT,7),{amount,color});
            else put(LRP,to(RESULT,7),{amount,color,temp(RESULT)});
        }
        put(MOV,{place(8,0)|15u<<16},{temp(RESULT)});
        code.push_back(0xffff);
        return std::move(code);
    }
};
