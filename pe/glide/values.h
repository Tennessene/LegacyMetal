#pragma once
// Numbers and layouts of Glide, as 3dfx published them. Levels and shapes count as in Glide 2.
#include <cstdint>

enum { TMU0, TMU1, TMUS };
enum { FN_ZERO, FN_LOCAL, FN_LOCAL_ALPHA, FN_OTHER, FN_OTHER_ADD_LOCAL, FN_OTHER_ADD_ALPHA, FN_DIFFERENCE, FN_BLEND, FN_DIFFERENCE_ADD_ALPHA,
       FN_BLEND_LOCAL, FN_MINUS_LOCAL_ADD_ALPHA=16 };
// The bit of ONE turns a factor around.
enum { BY_ZERO, BY_LOCAL, BY_OTHER_ALPHA, BY_LOCAL_ALPHA, BY_TEXTURE_ALPHA, BY_TEXTURE_COLOR, BY_ONE=8 };
enum { BY_DETAIL=BY_TEXTURE_ALPHA, BY_LOD=BY_TEXTURE_COLOR }; // In a texture unit
enum { LOCAL_ITERATED, LOCAL_CONSTANT, LOCAL_DEPTH };
enum { OTHER_ITERATED, OTHER_TEXTURE, OTHER_CONSTANT };
enum { BLEND_ZERO, BLEND_SRC_ALPHA, BLEND_COLOR, BLEND_DST_ALPHA, BLEND_ONE, BLEND_INV_SRC_ALPHA, BLEND_INV_COLOR, BLEND_INV_DST_ALPHA, BLEND_SATURATE=15 };
enum { BUFFER_FRONT, BUFFER_BACK, BUFFER_AUX, BUFFER_DEPTH, BUFFER_ALPHA, BUFFER_TRIPLE };
enum { DEPTH_OFF, DEPTH_Z, DEPTH_W, DEPTH_Z_BIAS, DEPTH_W_BIAS };
enum { FOG_OFF, FOG_ALPHA, FOG_TABLE, FOG_Z, FOG_MULT2=0x100, FOG_ADD2=0x200 };
enum { LFB_565, LFB_555, LFB_1555, LFB_888=4, LFB_8888, LFB_565_DEPTH=12, LFB_555_DEPTH, LFB_1555_DEPTH, LFB_ZA16, LFB_RLE16=128, LFB_ANY=255 };
enum { ORIGIN_UPPER, ORIGIN_LOWER, ORIGIN_ANY=255 };
enum { TEX_332, TEX_YIQ, TEX_A8, TEX_I8, TEX_AI44, TEX_P8, TEX_8332=8, TEX_AYIQ, TEX_565, TEX_1555, TEX_4444, TEX_AI88, TEX_AP88 };
enum { TABLE_NCC0, TABLE_NCC1, TABLE_PALETTE };
enum { HINT_STW };
enum { W_DIFF_TMU0=2, ST_DIFF_TMU0=4, W_DIFF_TMU1=8, ST_DIFF_TMU1=16 };
enum { LEVELS=9, TEXTURE_MEMORY=4<<20, FOG_STEPS=64 };

struct GrTmuVertex { float sow, tow, oow; };
struct GrVertex { float x, y, z, r, g, b, ooz, a, oow; GrTmuVertex tmu[TMUS]; };
static_assert(sizeof(GrVertex)==60);
struct GrTexInfo { int32_t small, large, aspect, format; void *data; };
struct GrLfbInfo { int32_t size; void *bits; uint32_t stride; int32_t mode, origin; };
struct GuNccTable { uint8_t y[16]; int16_t i[4][3], q[4][3]; uint32_t packed[12]; };
static_assert(sizeof(GuNccTable)==112);
struct GrTmuConfig { int32_t revision, megabytes; };
struct GrBoard { int32_t type, megabytes, revision, units, interleaved; GrTmuConfig unit[TMUS]; };
struct GrHwConfiguration { int32_t count; GrBoard boards[4]; };
static_assert(sizeof(GrHwConfiguration)==148);
struct GrState { char bytes[312]; };
struct GrPerfStats { uint32_t in, chroma, depth, alpha, out; };
struct GrMipMapInfo {
    int32_t sst, valid, width, height, aspect;
    void *data;
    int32_t format, mipmap, magnify, minify, clampS, clampT;
    uint32_t lodRegister, modeRegister, lodBias;
    int32_t largest, smallest, tmu; // lod_min is the largest picture
    uint32_t evenOdd, address;
    int32_t trilinear;
    GuNccTable ncc;
};
// Programs name these by number. Glide 2 knows the first 16.
static constexpr short resolutions[][2]={{320,200},{320,240},{400,256},{512,384},{640,200},{640,350},{640,400},{640,480},{800,600},{960,720},{856,480},
    {512,256},{1024,768},{1280,1024},{1600,1200},{400,300},{1152,864},{1280,960},{1600,1024},{1792,1344},{1856,1392},{1920,1440},{2048,1536},{2048,2048}};
