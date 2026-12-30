#pragma once
// Included by the turn overlay only. The local projection shares the BSP
// gates, rails, room elevations and OBJ stream with the inspection view.
#include "Elbow.hpp"
#include "math/trig.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/shop/Layout.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "register.hpp"
#ifndef SHOP_EXPOSURE
#include "RoomLighting.hpp"
#else
#include "WallLights.hpp"
#endif
#include "game/generated/streetlife.gen.hpp"
#include "system/RunnerTiles.hpp"
#include "system/TurnTiles.hpp"
namespace turns::elbow {
EWRAM_BSS RaySpan runner[120];
EWRAM_BSS Sight sight[120];
namespace {
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail+northWidth && farJamb<endWall);

// Compare logical column addresses in the editor even when two panels
// share their texels. Only resolve a byte offset when drawing a stripe.
using namespace generated::assets::walls;
#ifdef SHOP_LONGPLAY
// Align the sign with the free edge, reversing the shift on the return.
struct SignOffsets {
    int16_t shift[3][7]{};
    constexpr SignOffsets() {
        for (int area=0;area<3;++area) {
            const auto& boxes=area==Street ? level::cameraPath::street :
                              area==Hall ? level::cameraPath::market : partitions;
            for (int i=0;i<7;++i) {
                const auto& b=boxes[i];
                shift[area][i]=b.x0==-half ? half-b.x1 : b.x1==half ? -half-b.x0 : 0;
            }
        }
    }
};
constexpr SignOffsets signs{};
inline const uint16_t* facing(unsigned offset) {
    return reinterpret_cast<const uint16_t*>(textures::column(offset));
}
#else
// All addresses in a stripe must come from the same section as the
// collision row. Only the three doorway views use the resident wall pool.
struct Elevation {
    const uint8_t *ink, *zones;
    const uint16_t (*front)[480], (*back)[480], (*side)[2][2][64];
    const uint16_t* end;
};
constexpr Elevation elevations[]={
    {facadeInk,zone,fronts,returns,sides,nullptr},
    {market::facadeInk,market::zone,market::fronts,market::returns,market::sides,market::terminal},
    {street::facadeInk,street::zone,street::fronts,street::returns,street::sides,street::terminal}
};
static_assert(sizeof(fronts)==7*480*sizeof(uint16_t) && sizeof(returns)==sizeof(fronts));
static_assert(sizeof(sides)==9*2*2*64*sizeof(uint16_t) && sizeof(zone)==128);
constexpr bool validFacade(unsigned offset,bool tall) {
    const unsigned first=(offset&0xfff0u)<<2;
    const unsigned end=first+(tall ? 128 : 64);
    return (offset&13u)==(8u|unsigned(tall)) &&
           (tall ? first>=smallInkBytes && end<=sizeof(facadeInk) : end<=smallInkBytes);
}
static_assert([] {
    if (smallInkBytes>sizeof(facadeInk)) return false;
    for (auto district:zone) if (district>=7) return false;
    for (unsigned i=0;i<7;++i)
        for (unsigned u=0;u<480;++u)
            if (!validFacade(fronts[i][u],u<384) ||
                !validFacade(returns[i][u],u<384)) return false;
    for (const auto& district:sides)
        for (unsigned mip=0;mip<2;++mip)
            for (const auto& wall:district[mip])
                for (auto offset:wall) if (!validFacade(offset,mip==0)) return false;
    return true;
}(), "invalid facade tag, mip or column address");

#endif
#ifdef SHOP_AUDIO
#include "RadioShelf.hpp"
#endif

struct Tables {
    uint16_t scale[1537]{};
    constexpr Tables() {
        for (int i=4;i<=1536;++i) scale[i]=(131072+i/2)/i;
    }
    // scale[2*i] rounds to the same reciprocal. Only 1 exceeds a halfword.
    constexpr int inverse(int i) const { return i==1 ? 65536 : scale[2*i]; }
};
#ifdef SHOP_LONGPLAY
extern "C" const Tables longplayScale;
constexpr auto& table=longplayScale;
static_assert([] {
    constexpr Tables table{};
    constexpr unsigned scaleOffset=32768+133*64;
    for (unsigned i=0;i<1537;++i) {
        const auto* src=generated::assets::tiles+scaleOffset+2*i;
        if (table.scale[i]!=(src[0]|src[1]<<8)) return false;
    }
#else
constexpr Tables table{};
static_assert([] {
#endif
    if (table.inverse(0)!=0) return false;
    for (int i=1;i<=512;++i)
        if (table.inverse(i)!=(65536+i/2)/i) return false;
    return true;
}());
constexpr int limit(int a,int b) { return a<b ? a : b; }
inline int bound(int x) { return x<0 ? 0 : limit(x,80); }
__attribute__((always_inline)) inline int rayLength(int delta,int ray) {
    return ray ? (delta*table.inverse(__builtin_abs(ray))+128)>>8 : 65535;
}
struct Ray {
    int dx,dz;
    int xAt(int d) const { return (dx*d)>>8; }
    int zAt(int d) const { return (dz*d)>>8; }
};
// Folded longitudinal coordinates, including the two corners of each
// vertical riser. A texture row at a given depth has the same height
// across the entire Stockroom aisle.
using level::cameraPath::grades;
constexpr unsigned knotCount=[] {
    unsigned n=2;
    for (const auto& g:grades) n+=g.steps ? 2*g.steps : 2;
    return n;
}();
struct FloorKnot { int16_t z,y; };
struct FloorProfile {
    FloorKnot p[knotCount]{};
    // One height sample per sixteenth of a unit. A riser is always
    // aligned to a sample. Do not interpolate across a vertical edge.
#ifdef SHOP_LONGPLAY
    // Intern identical blocks without changing any height samples.
    uint8_t block[128]{};
    int16_t samples[24][16]{};
    constexpr int operator[](unsigned i) const { return samples[block[i>>4]][i&15]; }
#else
    int16_t base[2048]{};
#endif
    constexpr FloorProfile() {
        int i=0;
        p[i++]={-16384,floorY};
        for (const auto& g:grades) {
            const int z=g.z0+north-shutter.z;
            if (!g.steps) {
                p[i++]={int16_t(z),g.y0};
                p[i++]={int16_t(g.z1+north-shutter.z),g.y1};
            } else for (int j=0;j<g.steps;++j) {
                const int16_t edge=z+128+j*256;
                p[i++]={edge,int16_t(g.y0-j*64)};
                p[i++]={edge,int16_t(g.y0-j*64-64)};
            }
        }
        p[i]={32767,p[i-1].y};
#ifdef SHOP_LONGPLAY
        unsigned n=0;
        for (unsigned b=0;b<128;++b) {
            unsigned k=0;
            for (;k<n;++k) {
                unsigned j=0;
                while (j<16 && samples[k][j]==physicalGroundAt(256*b+16*j)) ++j;
                if (j==16) break;
            }
            if (k==n) {
                for (unsigned j=0;j<16;++j) samples[k][j]=physicalGroundAt(256*b+16*j);
                ++n;
            }
            block[b]=k;
        }
#else
        for (unsigned j=0;j<2048;++j) base[j]=physicalGroundAt(j*16);
#endif
    }
};
constexpr FloorProfile terrain{};
#ifdef SHOP_LONGPLAY
static_assert([] {
    for (unsigned j=0;j<2048;++j) if (terrain[j]!=physicalGroundAt(j*16)) return false;
    return true;
}());
#endif

// The far ceiling map reserves a corner sample for stair nosing.
// Sample one texel at constant UV on the projected row of a tread lip.
// This preserves the normal depth and the foreground's shadow blending.
struct Trim {
    uint8_t rows[knotCount];
    unsigned count;
};
EWRAM_BSS Trim trim;
constexpr int nosing=[] {
    using namespace generated::assets;
    for (int u=256;u<512;++u) {
        const unsigned tile=tilemap[40*64+(u>>3)];
        if (tiles[tile*64+(u&7)]==74) return u;
    }
    return -1;
}();
static_assert(nosing>=256);
GBA_COLD_CODE void trimFloor(RenderFrame& frame,LightingFrame& lights) {
    for (unsigned i=0;i<trim.count;++i) {
        const int y=trim.rows[i];
        auto& a=frame.affine[y];
        a.bg2X=nosing*256;
        a.bg2Y=320*256;
        a.bg2Pa=a.bg2Pc=0;
        lights.rows[y].front.bank=0;
    }
}

// Visit the grade breaks in depth order, retaining only the portion of
// each plane visible above the previous lip. Write the inverse projected
// height and tread accent into temporary depth slots. The published
// depth buffer will contain the actual camera-space intersection.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2")
int projectGrades(const View& eye,MapDepthFrame& depth) {
    trim.count=0;
    if (eye.z<north && (eye.x<wall || eye.cosine<=0)) return 160;
    int row=159;
    const int step=eye.cosine<0 ? -1 : 1;
    const int focus=eye.focal*__builtin_abs(eye.cosine);
    const int faceRate=step<0 && !eye.sine ? fixedRatioQ16(64,eye.focal) : 0;
    const int start=step<0 ? knotCount-1 : 0;
    for (int i=start;unsigned(i+step)<knotCount && row>=0;i+=step) {
        const auto a=terrain.p[i],b=terrain.p[i+step];
        const int span=(b.z-eye.z)*step;
        if (span<=0) continue;
        const int height=eye.y-b.y;
        const bool last=i+step==0 || i+step==int(knotCount)-1;
        const int projected=height>=0 ? int((unsigned(height)*focus+4095)>>12)
                                      : -int((unsigned(-height)*focus)>>12);
        if (!last && projected>span*(row-eye.horizon)) continue;
        // The table gives a close quotient. Correct the last pixel
        // against the unrounded product to keep the lip stationary.
        int y=1;
        if (!last && projected<=0) y=-sdiv(-projected,span);
        if (!last && projected>0) {
            const int shift=span<=12288 ? 3 : 5;
            const int index=(span+(1<<(shift-1)))>>shift;
            y=(projected*table.scale[index])>>(17+shift);
            while (y*span<projected) ++y;
            while ((y-1)*span>=projected) --y;
        }
        const int first=eye.horizon+y;
        if (first>row) continue;
        const bool vertical=a.z==b.z;
        const bool slope=!vertical && a.y!=b.y;
        if (!eye.sine && !eye.doubled && first>=0 && !last &&
            (vertical ? step<0 : step>0 || slope || terrain.p[i+2*step].z!=b.z) &&
            (trim.count==0 || trim.rows[trim.count-1]-first>=3))
            trim.rows[trim.count++]=first;
        const int end=first>0 ? first : 0;
        const int bright=!last && first>=0 ? 6 : 0;
        if (vertical) {
            const int face=faceRate ? (span*faceRate+8192)>>14 :
                           focus ? fixedRatioQ16(span*16,focus) : 0;
            for (;row>=end;--row) depth.rows[row]={limit(face,512*256),-10};
        } else if (slope) {
            // Intersect the centre ray with the actual sloping segment.
            // Do not round the extrapolated eye height to a world texel.
            const int dz=(b.z-a.z)*step;
            const int drop=(a.y-b.y)*step;
            const int intercept=height*dz-drop*(b.z-eye.z);
            const int rise=(drop*focus*step+2048)>>12;
            for (;row>=end;--row) {
                const int denominator=(row-eye.horizon)*dz-rise;
                const int rate=fixedRatioQ16(intercept,denominator)>>8;
                depth.rows[row]={limit(rate,512*256),-3};
            }
        } else {
            for (;row>=end;--row) {
                const int rate=(height*table.inverse(row-eye.horizon)+128)>>8;
                depth.rows[row]={limit(rate,512*256),0};
            }
        }
        depth.rows[end].backQ16+=bright;
    }
    return row+1;
}

// Unsigned Q32 phase wraps at the end of a whole column. Keep the
// row shift immediate in both the six- and seven-bit sampling kernels.
template<int Shift, int Nibble=-1>
__attribute__((always_inline)) inline void sampleRows(uint8_t* dst, const uint8_t* src,
                                                     unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef SYS_GBA
    // Keep four rows per group so the textured cap fits the turn overlay.
    constexpr int group=4;
    // Enter the unrolled group at its remainder. All samples, even a
    // single lintel texel, use the same phase lookup as the host loop.
    asm volatile(
        "rsb ip,%[count],#0\n"
        "and ip,ip,#%c[tail]\n"
        ".if %c[nibble] < 0\n"
        "add pc,pc,ip,lsl #4\n"
        ".else\n"
        "add ip,ip,ip,lsl #2\n"
        "add pc,pc,ip,lsl #2\n"
        ".endif\n"
        "nop\n"
        "1:\n"
        ".rept %c[group]\n"
        "ldrb ip,[%[src],%[v],lsr #%c[shift]]\n"
        ".if %c[nibble] == 0\n"
        "and ip,ip,#15\n"
        ".elseif %c[nibble] == 1\n"
        "mov ip,ip,lsr #4\n"
        ".endif\n"
        "ldrb ip,[%[lut],ip]\n"
        "add %[v],%[v],%[dv]\n"
        "strb ip,[%[dst]],#1\n"
        ".endr\n"
        "subs %[count],%[count],#%c[group]\n"
        "bgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [count] "+&r"(count)
        : [lut] "r"(lut), [src] "r"(src), [dv] "r"(dv), [shift] "i"(Shift),
          [group] "i"(group), [tail] "i"(group-1), [nibble] "i"(Nibble) : "ip","cc","memory");
#else
    const auto sample=[&](unsigned phase) {
        const unsigned pair=src[phase>>Shift];
        if constexpr (Nibble==1) return pair>>4;
        if constexpr (Nibble==0) return pair&15;
        return pair;
    };
    while (count>=8) {
#pragma GCC unroll 8
        for (int j=0;j<8;++j,v+=dv) dst[j]=lut[sample(v)];
        dst+=8;
        count-=8;
    }
    for (int j=0;j<count;++j,v+=dv) dst[j]=lut[sample(v)];
#endif
}
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count,const uint8_t* lut) {
    sampleRows<26>(dst,src,v,dv,count,lut);
}
// Select both the row shift and nibble once per visible span. A packed
// sample needs one extra ARM instruction, so its unrolled stride is 20 bytes.
TURN_CODE __attribute__((noinline)) void fineStripe(uint8_t* dst, unsigned offset,
                                                   unsigned v,unsigned dv,int count,const uint8_t* lut) {
    // A facade address counts 64-byte column pairs. The low nibble
    // carries the width, nibble selection and storage tag. Test this
    // tag before the radio bit as a large facade may also set bit 15.
#ifdef SHOP_LONGPLAY
    const auto* src=textures::column(offset&~3u);
#else
    const auto* src=offset&8 ? elevations[bank].ink+((offset&0xfff0u)<<2) :
#ifdef SHOP_AUDIO
        offset&32768 ? shelfInk+(offset&32760u) :
#endif
        textures::column(offset&~7u);
#endif
    if (offset&1) {
        if (offset&2) sampleRows<25,1>(dst,src,v,dv,count,lut);
        else sampleRows<25,0>(dst,src,v,dv,count,lut);
    } else {
        if (offset&2) sampleRows<26,1>(dst,src,v,dv,count,lut);
        else sampleRows<26,0>(dst,src,v,dv,count,lut);
    }
}
#ifndef SHOP_LONGPLAY
static_assert(sizeof(arch)==480 && sizeof(door)==sizeof(arch) &&
              sizeof(terminal)==sizeof(arch) && sizeof(arcade)==sizeof(arch) &&
              sizeof(gallery)==sizeof(arch) && sizeof(railDetail)==128);
#endif
inline int panelIndex(int u,int d,int focal,int threshold=32) {
    // The second part of each table holds a 96x64 area-filtered mip.
    // Switch earlier for textured partitions to suppress fine grain.
    // The stock end wall keeps its existing 3.2 samples per unit.
    const int x=clamp(u>>4,384);
    return d>focal*threshold ? 384+(x>>2) : x;
}
#ifndef SHOP_LONGPLAY
// The bank carries the height and inspection flags. Each byte ID
// addresses a pair of packed stripes and selects the high or low nibble.
constexpr unsigned stripeOffset(unsigned id,unsigned bank) {
#ifdef SHOP_AUDIO
    // The radio replaces only Stockroom columns. Its IDs occupy the
    // unused high end of the byte range in each height bank.
    if (id>=shelfFirst && (bank==1 || bank==mipBase)) {
        id-=shelfFirst;
        bank=32768u | ((bank&1) ? 1 : shelfMip);
    }
#endif
    return bank+((id>>1)<<(6+(bank&1)))+((id&1)<<1);
}
// Expand the compact legacy bank IDs at compile time. Every wall now
// supplies the same packed address to the sampler, including the radio.
struct Facing {
    uint16_t values[480]{};
    constexpr Facing(const uint8_t* ids) {
        for (unsigned i=0;i<480;++i)
            values[i]=stripeOffset(ids[i],i>=384 ? mipBase : 1);
    }
};
constexpr Facing archFace{arch},doorFace{door},arcadeFace{arcade},galleryFace{gallery};
#ifdef SHOP_AUDIO
constexpr Facing endFace{shelf.values};
#else
constexpr Facing endFace{terminal};
#endif
#else
inline unsigned district(int z) {
    return zones[bank][clamp((z+shutter.z-north)>>8,128)];
}
#endif
#ifndef SHOP_LONGPLAY
inline unsigned district(int z) {
    // The drawing eye can extend past the last wall during a reversal.
    return elevations[bank].zones[clamp((z+shutter.z-north)>>8,128)];
}
#ifndef SHOP_EXPOSURE
// Beyond the shutter light's last half-cell the Stockroom level is
// constant. Fold the existing gain and grade lookups together there.
struct StockLight {
    uint8_t offset[65]{};
    constexpr StockLight() {
        for (int i=0;i<=64;++i)
            offset[i]=light::grade[(light::ambient[2]*light::gain[i]+64)>>7];
    }
};
constexpr StockLight stockLight{};
#endif /* ! SHOP_EXPOSURE */
#endif
// One distance sample holds two 6-bit rail colors and the 4-bit
// countertop light grade. Neither bank needs an extra lighting table.
struct TreadShades {
    uint16_t pair[65]{};
    constexpr TreadShades() {
        constexpr int level=light::aisles[0].levels[(produce.z0+produce.z1)>>9];
        for (unsigned i=0;i<65;++i) {
            pair[i]=light::grade[(level*light::gain[i]+64)>>7]<<8;
            for (int k=0;k<2;++k) {
                const int ink=((light::ambient[k]+4)*light::gain[i]+128)>>11;
#ifndef SHOP_EXPOSURE
                pair[i]|=(32+3*(ink ? ink-1 : 0))<<(6*k);
#else
                pair[i]|=(ink ? ink : 1)<<(6*k);
#endif
            }
        }
    }
};
constexpr TreadShades shades{};
// Each frame starts with an empty cache. Along a straight rail, every
// unobstructed ray sees the same front and back planes. Cache just the
// repeated lower rows. The hit token and guard mask stay per ray.
struct Rail {
    // Bound the stack cost. New texture IDs and taller spans take
    // the ordinary path. Each word holds four vertical samples.
    static constexpr int kinds=7, words=6, firstWord=20-words;
    int front,back,room,edge,top;
    unsigned valid;
    uint32_t rows[kinds][words];
};
struct Column {
    const View& eye;
    int recip;
    uint32_t samples[20];
    int subjectDepth,subjectEdge,visible;
    uint32_t* hits;
    int count;
    Rail* rail=nullptr;
    uint8_t* data() { return reinterpret_cast<uint8_t*>(samples); }
    // Scale is pixels per Q8 distance in Q12, before OBJ expansion.
    __attribute__((always_inline))
    int projectY(int y,int scale) const {
        return bound((eye.horizon+(((eye.y-y)*scale+2048)>>12))>>1);
    }
    __attribute__((always_inline))
    int scale(int d) const { return (eye.focal*table.scale[d<32 ? 4 : limit(1536,(d+4)>>3)])>>8; }
#ifdef SHOP_EXPOSURE
    int exposure=0;
#endif
    int room=0;
    int base=floorY;
    Ray ray{};
#ifdef SHOP_LONGPLAY
    int inverseX=0, inverseZ=0;
#endif
    uint32_t cap[2][20]{};
    bool prepared=false;
    alignas(2) Span surface{}, cachedSurface{};
#ifndef SHOP_EXPOSURE
    const uint8_t* sides=nullptr;
#endif /* ! SHOP_EXPOSURE */
    uint8_t* tread(int k) { return reinterpret_cast<uint8_t*>(cap[k]); }
    // The Hall shutter hides the vault rails. Reuse their scanline cache
    // for the textured counter, once per frame on the first visible span.
#ifdef SYS_GBA
    __attribute__((target("thumb")))
#endif
    GBA_OPTIMIZE("Os") __attribute__((noinline)) void prepare(int plane,int shift) {
        prepared=true;
        const int h=(eye.y-plane)*eye.focal>>8;
        for (int i=0;i<80;++i) {
            const int dy=2*i+1-eye.horizon;
            const unsigned depth=dy>0 ? (h*table.inverse(dy)+16384)>>15 : 64;
            const int ink=shades.pair[depth<64 ? depth : 64]>>shift;
            tread(0)[i]=ink&63;
            tread(1)[i]=(ink>>6)&63;
        }
    }
    // A close counter can cover most of the frame. Copy the aligned
    // interior four pixels at a time, preserving both partial words.
    GBA_OPTIMIZE("Os") __attribute__((noinline)) void copyCap(int k,int from,int end) {
        if (!prepared) prepare(railY,0);
        const auto* src=tread(k);
        while ((from&3) && from<end) { data()[from]=src[from]; ++from; }
        while (from+4<=end) {
            samples[from>>2]=cap[k][from>>2];
            from+=4;
        }
        for (;from<end;++from) data()[from]=src[from];
    }
    TURN_CODE __attribute__((noinline)) void face(unsigned offset,int d,int lo,int hi) {
        if (lo>=hi) return;
        const int step=(d*recip)>>8;
        int t=(ceilingY-eye.y+base-floorY)*102+(2*lo+1-eye.horizon)*step;
        // Lowered wall panels stand on the local floor. Close the taller
        // plenum above them with a shadowed fascia instead of wrapping
        // a second copy of the bottom of the painted panel.
        if (base<floorY && t<0) {
            while (lo<hi && t<0) {
#ifndef SHOP_EXPOSURE
                data()[lo++]=bank==Street ? 0 : 35;
#else
                data()[lo++]=bank==Street ? 0 : 2;
#endif
                t+=step*2;
            }
            if (lo==hi) return;
        }
#ifndef SHOP_EXPOSURE
        const int z=eye.z+ray.zAt(d);
        const uint8_t* lut;
        if (!bank && room==2 && z>=north+8*256-128)
            lut=light::ink+stockLight.offset[limit(64,(d+64)>>7)];
        else
            lut=light::ramp(light::local(room,eye.x+ray.xAt(d),z),light::fade(d));
        if (offset>>16) {
            lut=sides+((offset>>16)-1)*sizeof(light::ink)+(lut-light::ink);
            offset&=65535;
        }
#else
        // Preserve cross-door spill for the arch, shutter and terminal walls.
        const int level=exposure ? exposure : light::local(room,eye.x+ray.xAt(d),eye.z+ray.zAt(d));
        const auto* lut=light::ramp(level,light::fade(d));
#endif
        fineStripe(data()+lo,offset,unsigned(t)<<14,unsigned(step)<<15,hi-lo,lut);
    }
#ifdef SYS_GBA
    __attribute__((target("thumb")))
#endif
    GBA_COLD_CODE GBA_OPTIMIZE("Os") void remember(int d,int back,int edge,int top,unsigned kind) {
        Rail& m=*rail;
        if (m.valid && (m.front!=d || m.back!=back || m.room!=room)) return;
        m.front=d; m.back=back; m.room=room; m.edge=edge; m.top=top;
        m.valid|=1u<<kind;
        for (int i=edge>>2;i<20;++i) m.rows[kind][i-Rail::firstWord]=samples[i];
    }
    // Keep the rail walk in ARM on both targets. A vault can
    // require a fresh cap and a foreground hit on every ray.
    TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) int counter(int d,int back,int u,int cut) {
        const unsigned kind=railDetail[(u>>4)&127];
        Rail& m=*rail;
        const bool reuse=cut==80 && kind<Rail::kinds && (m.valid&(1u<<kind)) &&
                         m.front==d && m.back==back && m.room==room;
        const int edge=reuse ? m.edge : projectY(railY,scale(back));
        if (edge==80) return cut;
        if (d<subjectDepth) visible=limit(visible,back<=subjectDepth ? edge : subjectEdge);
        hits[++count]=unsigned(d)|(unsigned(edge)<<16);
        if (reuse) {
            // The contact pass needs the same visible tread as a fresh ray.
            if (edge<m.top && m.top>surface.bottom) surface={uint8_t(edge),uint8_t(m.top)};
            // Preserve preceding pixels in the partially covered word.
            const unsigned mask=~0u<<((edge&3)*8);
            const int first=edge>>2;
            samples[first]^=(samples[first]^m.rows[kind][first-Rail::firstWord])&mask;
            for (int i=first+1;i<20;++i) samples[i]=m.rows[kind][i-Rail::firstWord];
            return edge;
        }
        const int frontScale=scale(d);
        const int top=limit(cut,projectY(railY,frontScale));
        const int bottom=limit(cut,projectY(floorY,frontScale));
        int a=limit(cut,edge);
        const auto* texture=textures::column(railBase+64*kind);
        constexpr int shift=16;
        if (a<top) {
            copyCap(room,a,top);
            // A return or display behind the rail must not replace its top.
            if (top>surface.bottom) surface={uint8_t(a),uint8_t(top)};
        }
        const unsigned step=(d*recip*5)>>10;
        if (top<bottom) stripe(data()+top,texture,0,step<<shift,bottom-top,
            light::ramp(light::ambient[room],light::fade(d)));

        if (bottom==80 && edge>=4*Rail::firstWord && edge<=top && kind<Rail::kinds &&
            !(m.valid&(1u<<kind)) && (!eye.sine || !eye.cosine))
            remember(d,back,edge,top,kind);
        return a;
    }
};

#ifdef SYS_GBA
#define DISPLAY_CODE TURN_CODE __attribute__((target("thumb")))
#else
#define DISPLAY_CODE
#endif
// Both axes use the same intersection math. Share one Thumb routine
// so the turn overlay only holds one copy of the reciprocal lookup.
DISPLAY_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
int displayDistance(int offset,int direction) {
    return rayLength(__builtin_abs(offset),direction);
}
DISPLAY_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) int displays(Column& col,Ray ray,int depth,
                                                 int roomCut,int gap,[[maybe_unused]] int i) {
    const auto& eye=col.eye;
    const auto dx=ray.dx,dz=ray.dz;
    const auto tx=[&](int x) DISPLAY_CODE {return displayDistance(x-eye.x,dx);};
    const auto tz=[&](int z) DISPLAY_CODE {return displayDistance(z-eye.z,dz);};
    // The boom can pass above one display while looking
    // across the aisle at the other. Draw both intervals.
    const int edge=recess;
    const int begin=eye.x>=edge ? 0 : dx>0 ? tx(edge) : depth;
    const int end=dx<0 ? limit(depth,tx(edge)) : depth;
    if (begin<end) {
        int cut=dx<0 ? roomCut : gap;
        auto display=[&](int a,int b,int u) DISPLAY_CODE __attribute__((noinline)) {
            if (a>=b) return;
            const int line=col.counter(a,b,u,cut);
#ifdef STAGE_CAMERA
            audit::mark(i,line,limit(cut,col.projectY(floorY,col.scale(a))),audit::HighRail,a);
#endif
            gap=limit(line,gap);
            cut=line;
        };
        // An eye east of the display in the Stockroom enters the
        // Gallery through the shutter, already west of this counter.
        if (eye.z<south || (eye.x>eastCounter && eye.z<north)) {
            const int leaveSouth=eye.z<south ? (dz>0 ? tz(south) : end) : 0;
            const int leaveEast=eye.x>eastCounter ? (dx<0 ? tx(eastCounter) : end) : 0;
            display(begin,limit(end,leaveSouth>leaveEast ? leaveSouth : leaveEast),eye.z);
        }
        const int side=dz<0 && eye.z>=south ? tz(south) : end;
        const int far=dx>0 && eye.x<=eastCounter ? tx(eastCounter) : end;
        const int d=limit(side,far);
        display(d<begin ? begin : d,end,side<far ? eye.x+ray.xAt(d) : eye.z+ray.zAt(d));
    }
    return gap;
}

#undef DISPLAY_CODE

// Project the two front-facing edges of each Stockroom box once. The
// disjoint longitudinal intervals give a back-to-front order on both
// sides of the eye. A signed plane stores -X, +Z, or zero for clear.
using level::cameraPath::partitions;
constexpr int partitionCount=sizeof(partitions)/sizeof(partitions[0]);
static_assert(shutterCenter>half && north>0 && partitionCount<=8);
static_assert([] {
    for (int i=1;i<partitionCount;++i)
        if (partitions[i-1].z1>partitions[i].z0) return false;
    return true;
}());
EWRAM_SCRATCH int16_t stops[120];
// Low faces keep the signed plane and carry the slot in its three
// aligned low bits. A clear ray is zero even for Street slot zero.
constexpr int slotMask=7;
static_assert([] {
    for (const auto& b:streetBays)
        if ((b.x0|b.x1|b.z0|b.z1)&slotMask) return false;
    constexpr auto b=level::cameraPath::market[counterSlot];
    return !((shutterCenter|north|shutter.z|b.x0|b.x1|b.z0|b.z1)&slotMask);
}());
// The multiboot resident load area holds the other rays but is too
// small for this additional plane. Zero-fill it without growing the ROM.
EWRAM_BSS int16_t lowFaces[120];
// Keep the clipper and its callers together in compact Thumb code.
// The ray loop and straight sweeps retain their fast overlay placement.
#ifdef SYS_GBA
#define PROJECT_CODE GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb")))
#else
#define PROJECT_CODE
#endif
struct Projector {
    const View& eye;
    int inv;
    Ray first,last;
    // Compute the two boundary rays once using the same ARM helper
    // for partitions and exposed opening edges.
    GBA_COLD_CODE GBA_OPTIMIZE("Os") void init() {
        first=ray(0);
        last=ray(119);
    }
    __attribute__((always_inline)) Ray ray(int i) const {
        const int sample=paired(i,eye.rayEdge) ? 2*(i&~1)+1 : 2*i;
        const int q=((sample-119)*inv)>>8;
        return {(eye.sine*256+eye.cosine*q)>>12,(eye.cosine*256-eye.sine*q)>>12};
    }
    // Test the actual quantized raster rays. Each edge defines a half
    // space with at most one transition over this field of view.
    static int cross(Ray ray,Point p) { return ray.dx*p.z-ray.dz*p.x; }
    PROJECT_CODE bool clip(Point p,int& lo,int& hi) const {
        const bool left=cross(first,p)>=0;
        if (left==(cross(last,p)>=0)) return left;
        int a=0,b=119;
        // In the parking section every ray covers two columns. Test
        // one boundary per pair and never search the same ray twice.
        const int step=eye.rayEdge==60 ? 2 : 1;
        if (step==2) b=118;
        while (b-a>step) {
            const int mid=((a+b)>>1)&-step;
            if (left==(cross(ray(mid),p)>=0)) a=mid;
            else b=mid;
        }
        if (left) hi=limit(hi,b);
        else if (lo<b) lo=b;
        return lo<hi;
    }
    PROJECT_CODE void span(Point left,Point right,int plane,int16_t* output) const {
        int lo=0,hi=120;
        if (!clip(left,lo,hi) || !clip({-right.x,-right.z},lo,hi)) return;
        for (int i=lo;i<hi;++i) output[i]=plane;
    }
    PROJECT_CODE void box(int i,int x,int z) const {
        if (eye.cutaway&(1u<<i)) return;
        const auto& p=panels()[i];
        const int a=p.x0-x,b=p.x1-x,c=p.z0-z,d=p.z1-z;
        // On an east/west view the two outer rays bound the entire
        // visible interval along the aisle at the far end of this box.
        if (!eye.cosine) {
            const int dist=eye.sine>0 ? b : -a;
            if (dist<=0 || (c*256>first.dz*dist && c*256>last.dz*dist) ||
                (d*256<first.dz*dist && d*256<last.dz*dist)) return;
        }
        const bool low=lowMask()&(1u<<i);
        auto* output=low ? lowFaces : stops;
        const int tag=low ? i : 0;
        if (a>0) span({a,d},{a,c},(-eye.x-a)|tag,output);
        if (b<0) span({b,c},{b,d},(-eye.x-b)|tag,output);
        if (c>0) span({a,c},{b,c},(eye.z+c)|tag,output);
        if (d<0) span({b,d},{a,d},(eye.z+d)|tag,output);
    }
};
// On the long straights orient X and Z towards the eye's heading.
// A face interval is bounded by two slopes. Compare the quantized ray
// directly with each bound, then snap the crossing to the midpoint rule.
struct Straight {
    int inv,lo,hi;
    int rayEdge;
    // Repeated searches on the same frame make this worth keeping
    // resident even when the per-partition setup runs in EWRAM.
#ifdef SYS_GBA
    __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
    int edge(int x,int z,int strict) const {
        if (z<=0) return x<0 ? 0 : 120;
        const int bound=x*256+strict;
        if (bound<=((-119*inv)>>8)*z) return 0;
        if (bound>((119*inv)>>8)*z) return 120;
        int i=0;
        for (int bit=64;bit;bit>>=1) {
            const int k=i+bit;
            if ((((2*k-121)*inv)>>8)*z<bound) i=k;
        }
        if ((i&1) && paired(i,rayEdge))
            i+=((((2*i-120)*inv)>>8)*z<bound) ? 1 : -1;
        return i;
    }
#ifdef SYS_GBA
    __attribute__((target("thumb")))
#endif
    TURN_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os") void span(int a,int b,int plane) {
        if (a<lo) a=lo;
        if (b>hi) b=hi;
        if (a>=b) return;
        for (int j=a;j<b;++j)
            if (!stops[j]) stops[j]=plane;
        // This interval is now solid, including any nearer occluders.
        // Advance each touched bound directly to its first possible hole.
        if (lo==a) {
            lo=b;
            while (lo<hi && stops[lo]) ++lo;
        }
        if (hi==b && lo<hi) {
            hi=a;
            while (lo<hi && stops[hi-1]) --hi;
        }
    }
};
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE void straightPartitions(const View& eye,int x,int z,int inv) {
    const bool back=eye.cosine<0;
    const int step=back ? -1 : 1;
    Straight p{inv,0,120,eye.rayEdge};
    for (int i=back ? partitionCount-1 : 0;unsigned(i)<partitionCount && p.lo<p.hi;i+=step) {
        const auto& box=panels()[i];
        const int far=back ? z-box.z0 : box.z1-z;
        if (far<=0 || (eye.cutaway&(1u<<i))) continue;
        const int near=back ? z-box.z1 : box.z0-z;
        const int left=back ? x-box.x1 : box.x0-x;
        const int right=back ? x-box.x0 : box.x1-x;
        const int lo=p.edge(left,near,0),hi=p.edge(right,near,1);
        const int tag=lowMask()&(1u<<i) ? i : 0;
        if (near>0) p.span(lo,hi,(eye.z+step*near)|tag);
        if (left>0) p.span(p.edge(left,far,0),lo,(-eye.x-step*left)|tag);
        if (right<0) p.span(hi,p.edge(right,far,1),(-eye.x-step*right)|tag);
    }
}
PROJECT_CODE void projectPartitions(const View& eye,int inv) {
    // Keep the word fill even when compiling for size.
    __builtin_memset(stops,0,sizeof(stops));
    const int x=eye.x-shutterCenter, z=eye.z-north+shutter.z;
    // From the Arcade and the west end of the Gallery, the left
    // shutter jamb can hide every partition. Allow for reciprocal
    // rounding as well as the quantized aperture intersection.
    if (z<shutter.z && x<shutter.left-32) {
        int i=0;
        for (const auto& p:panels()) {
            if ((shutter.left-x-32)*(p.z0-shutter.z) <=
                (p.x1-shutter.left+32)*(shutter.z-z)) break;
            ++i;
        }
        if (i==partitionCount) return;
    }
    if (!eye.sine && __builtin_abs(eye.cosine)==4096)
        return straightPartitions(eye,x,z,inv);
    Projector view{eye,inv,{},{}};
    view.init();
    int i=0;
    while (i<partitionCount && panels()[i].z1<=z) ++i;
    if (view.first.dz<0 || view.last.dz<0)
        for (int j=0;j<i;++j) view.box(j,x,z);
    if (view.first.dz>0 || view.last.dz>0)
        for (int j=partitionCount-1;j>i;--j) view.box(j,x,z);
    if (i<partitionCount) view.box(i,x,z);
}

#include "WallStairs.hpp"
#include "StreetCover.hpp"

// The compact wall loop leaves space in the turn overlay for both
// stacked car spans and the per-pixel part of the overhead fixtures.
GBA_OPTIMIZE("Os", "no-tree-loop-distribute-patterns")
TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,int subjectDepth,
        ObjFrame& page,int inv,int origin,bool through
#ifndef SHOP_EXPOSURE
        ,const uint8_t* sideInk
#endif
        ) {
    const int terminal=stockEnd+eye.endInset;
#ifdef SHOP_LONGPLAY
    const auto* endPanel=facing(!bank ? terminalOffset : bank==Street ? exitOffset : marketOffset);
    const auto* rearPanel=facing(bank ? terminalOffset : doorOffset);
    const auto* arcadePanel=facing(arcadeOffset);
    const auto* galleryPanel=facing(galleryOffset);
    const auto* archPanel=facing(archOffset);
    const auto* sides=reinterpret_cast<const uint16_t (*)[2][2][64]>(facing(sideOffset));
#else
    const auto& section=elevations[bank];
    const auto* fronts=section.front;
    const auto* returns=section.back;
    const auto* sides=section.side;
    const auto* endPanel=bank ? section.end : endFace.values;
    const auto* rearPanel=bank ? endFace.values : doorFace.values;
#ifdef STAGE_CAMERA
    const auto* zone=section.zones;
    audit::eye=eye;
    audit::subject={};
    audit::wrongPanel=false;
#endif
#endif
    Column col{eye,(inv*102+128)>>8,{},subjectDepth,0,80,nullptr,0};
#ifndef SHOP_EXPOSURE
    col.sides=sideInk;
#endif /* ! SHOP_EXPOSURE */
    auto* out=page.words;
    Rail memo;
    memo.valid=0;
    col.rail=&memo;
    col.subjectEdge=col.projectY(railY,col.scale(subjectDepth));
    // Eastbound rays through the arch cannot cross the Arcade rail.
    // Above the west return only its cap is visible. Its far plane
    // has constant depth except where the ray exits at the short end.
    const int crossing=wall-eye.x;
    const int cap=through && eye.x<counterX ? col.projectY(railY,col.scale(counterX-eye.x)) : 80;
    const int lintel=through ? col.projectY(gate.top,col.scale(crossing)) : 0;
    const int head=lintel ? col.projectY(lintelY,col.scale(crossing)) : 0;
    for (int i=0;i<120;++i) {
        // Use the same sample for paired color and guard masks.
        const bool pair=paired(i,eye.rayEdge);
        const int q=((2*i+int(pair)-119)*inv)>>8;
        const int dx=(eye.sine*256+eye.cosine*q)>>12;
        const int dz=(eye.cosine*256-eye.sine*q)>>12;
        const Ray ray{dx,dz};
        col.ray=ray;
        col.room=origin;
        // The same ray can cross two rooms, a rail and a low return.
        // Fetch each reciprocal once for all of those intersections.
        const int ix=table.inverse(__builtin_abs(dx)), iz=table.inverse(__builtin_abs(dz));
#ifdef SHOP_LONGPLAY
        col.inverseX=ix;
        col.inverseZ=iz;
#endif
        const auto tx=[&](int x) TURN_CODE __attribute__((always_inline)) {
            return dx ? (__builtin_abs(x-eye.x)*ix+128)>>8 : 65535;
        };
        const auto tz=[&](int z) TURN_CODE __attribute__((always_inline)) {
            return dz ? (__builtin_abs(z-eye.z)*iz+128)>>8 : 65535;
        };
#pragma GCC unroll 20
        for (int j=0;j<20;++j) col.samples[j]=0;
#ifdef STAGE_CAMERA
        audit::mark(i,0,80,audit::Plane,0);
#endif
        col.hits=page.portal.words+i*stride;
        col.count=0;
        col.surface={};
        col.visible=80;
        int above=0;
        unsigned arches=0;
        int room=origin, start=0, gap=80;

        if (through && unsigned(eye.z+ray.zAt(crossing)-nearJamb)<unsigned(farJamb-nearJamb)) {
            if (cap<80) {
                gap=cap;
                if (dz<0 && eye.z+ray.zAt(counterX-eye.x)<counterZ)
                    gap=col.projectY(railY,col.scale(tz(counterZ)));
                col.hits[++col.count]=unsigned(gap)<<16;
                col.visible=gap<col.subjectEdge ? col.subjectEdge : gap;
                col.copyCap(0,gap,80);
                col.surface={uint8_t(gap),80};
#ifdef STAGE_CAMERA
                audit::mark(i,gap,80,audit::LowRail,0);
#endif
            }
            if (lintel) {
                const int u=panelIndex(center+half-eye.z-ray.zAt(crossing),crossing,eye.focal);
#ifdef SHOP_EXPOSURE
                col.exposure=0;
#endif
#ifdef SHOP_LONGPLAY
                col.face(archPanel[u],crossing,head,lintel);
#else
                col.face(archFace.values[u],crossing,head,lintel);
#endif
#ifdef STAGE_CAMERA
                audit::mark(i,head,lintel,audit::Arch,crossing);
#endif
                if (crossing<subjectDepth) above=lintel;
                sight[i].lintel[arches++]=crossing|(lintel<<16);
                start=lintel;
            }
            room=1;
        }
        // Walk strictly forward through the two possible partitions.
        // The same face and texture coordinate are used from either side.
        for (;;) {
            col.room=room;
            int xEnd=room==0 ? (dx>0 ? wall : -half) :
                           room==1 ? (dx>0 ? east : wall) :
                           shutterCenter+(dx>0 ? half : -half);
            int zEnd=room==0 ? (dz>0 ? endWall : 0) :
                           room==1 ? (dz>0 ? north : southWall) :
                           (dz>0 ? terminal : north);
            // The two exposed sides of the step into the display
            // recess meet at (recess,aisle). Test the ray against
            // that corner before selecting a terminal face.
            if (room==1) {
                const int cross=(eye.z-aisle)*dx-(eye.x-recess)*dz;
                if (eye.x>=recess && dx<0 && cross>0) xEnd=recess;
                else if (dz<0 && (dx<0 || (eye.x<recess && cross<=0))) zEnd=aisle;
            }
            if (room==2) {
                const int plane=stops[i];
                if (plane<0) xEnd=-plane;
                if (plane>0) zEnd=plane;
            }
            const int xd=tx(xEnd), zd=tz(zEnd);
            // Behind the Stockroom shelves, outward peripheral rays
            // continue to the side panels. Never reflect a negative hit
            // off the back of the shelves into the visible half-space.
            const bool alongX=xd<zd || (zEnd==terminal && eye.z>=terminal);
            const int depth=alongX ? xd : zd;
            const int coord=alongX ? eye.z+ray.zAt(depth) : eye.x+ray.xAt(depth);
            const int scale=col.scale(depth);
            // Only the lintel and the laundry block rise above the parapet.
            int crest=ceilingY;
            if (room!=2 && origin!=2) {
                crest=parapetY;
                if (alongX && xEnd==wall && __builtin_abs(coord-center)<gate.right+480)
                    crest=lintelY;
                if (!alongX && zEnd==north && coord>=shutterCenter-half)
                    crest=shutterY;
            }
            const int top=col.projectY(crest,scale);
            // A terminal cutaway can see a side wall beyond the authored
            // end. Continue the last flat instead of wrapping its height.
#ifdef SHOP_LONGPLAY
            col.base=room==2 ? terrain[clamp((alongX ? coord : zEnd)>>4,2048)] : floorY;
#else
            col.base=room==2 ? terrain.base[clamp((alongX ? coord : zEnd)>>4,2048)] : floorY;
#endif
            const int bottom=col.projectY(col.base,scale);
            const int first=top>start ? top : start;
            // Only the part above the previous counter remains visible.
            // Clip the tread at the room boundary as well.
            const int roomCut=gap;
            if (room!=2) {
                const int rail=room ? eastRail : northRail;
                const int sign=room ? dx : dz;
                const int from=room ? eye.x : eye.z;
                const int width=room ? eastWidth : northWidth;
                const bool inside=unsigned(from-rail)<=unsigned(width);
                if (inside || (sign>0 ? from<rail : from>rail+width)) {
                    const int front=rail+(sign<0 ? width : 0);
                    const int back=rail+(sign>0 ? width : 0);
                    // From above the tread there is no front face. The
                    // remaining top still runs to the exit or room wall,
                    // even for a ray exactly parallel to the long edge.
                    const int d=inside ? 0 : room ? tx(front) : tz(front);
                    const int end=limit(depth,room ? tx(back) : tz(back));
                    if (d<end) {
                        const int cut=gap;
                        gap=col.counter(d,end,room ? eye.z+ray.zAt(d) : eye.x+ray.xAt(d),cut);
#ifdef STAGE_CAMERA
                        audit::mark(i,gap,limit(cut,col.projectY(floorY,col.scale(d))),
                                    audit::LowRail+room,d);
#endif
                    }
                }
            }
            // Both low displays run from the back of the vault rail
            // to the outer wall. West of the rail there is only one
            // interval, clipped by the vault in front of it.
            if (room==1 && eye.x<recess && eye.z>=south && dx>0) {
                const int entry=tx(recess);
                if (entry<depth) {
                    const int eastD=tx(eastCounter);
                    int d=dz<0 ? limit(eastD,tz(south)) : eastD;
                    if (d<entry) d=entry;
                    if (d<depth) {
                        const int u=d==eastD ? eye.z+ray.zAt(d) : eye.x+ray.xAt(d);
                        const int cut=gap;
                        gap=col.counter(d,depth,u,cut);
#ifdef STAGE_CAMERA
                        audit::mark(i,gap,limit(cut,col.projectY(floorY,col.scale(d))),audit::HighRail,d);
#endif
                    }
                }
            } else if (room==1 && (dx>0 || eye.x>eastCounter || eye.z<south ||
                       (eye.x>recess && dz<0 && (eye.x-recess)*dz<(eye.z-south)*dx))) {
                // A ray leaving the displays' depth range before
                // reaching their side cannot see any part of them.
                gap=displays(col,ray,depth,roomCut,gap,i);
            }
            // The low return on the west side leaves space above it for
            // the trailing camera. Its footprint also blocks the body.
            if (!room && (eye.x<counterX || dx<0) && (eye.z>counterZ || dz>0)) {
                const int side=eye.x<counterX ? 0 : tx(counterX);
                const int front=eye.z>counterZ ? 0 : tz(counterZ);
                const int d=side>front ? side : front;
                int back=depth;
                if (dx>0) back=limit(back,tx(counterX));
                if (dz<0) back=limit(back,tz(counterZ));
                if (d<back) {
                    // On the return this counter is in front of the low
                    // rail. Overwrite that rail, preserving any earlier room.
                    const int cut=dz<0 ? roomCut : gap;
                    const int edge=col.counter(d,back,side>front ? eye.z+ray.zAt(d) : eye.x+ray.xAt(d),cut);
                    gap=limit(edge,gap);
#ifdef STAGE_CAMERA
                    audit::mark(i,edge,limit(cut,col.projectY(floorY,col.scale(d))),audit::LowRail,d);
#endif
                }
            }
            // 6.4 source texels per world unit, sampled every two
            // screen rows. Filter when the footprint exceeds 1.6.
            const bool distant=depth>eye.focal*32;
#ifdef SHOP_LONGPLAY
            const auto* shelves=room ? galleryPanel : arcadePanel;
#else
            const auto& shelves=room ? galleryFace.values : arcadeFace.values;
#endif
            const uint16_t* panel;
#ifndef SHOP_EXPOSURE
            unsigned tint=0;
#endif /* ! SHOP_EXPOSURE */
            int next=-1;
#ifdef SHOP_EXPOSURE
            col.exposure=0;
#endif
            if (alongX && xEnd==wall) {
                const int u=panelIndex(center+half-coord,depth,eye.focal);
#ifdef SHOP_LONGPLAY
                panel=&archPanel[u];
#else
                panel=&archFace.values[u];
#endif
                if (coord>=nearJamb && coord<farJamb) next=1-room;
            } else if (!alongX && zEnd==north && coord>=shutterCenter-half) {
                const int u=panelIndex(coord-shutterCenter+half,depth,eye.focal);
                panel=&rearPanel[u];
                if (!bank && coord>=shutterCenter+shutter.left && coord<shutterCenter+shutter.right)
                    next=3-room;
            } else if ((!room && !alongX && zEnd==endWall) ||
                       (room==1 && alongX && xEnd==east)) {
                // End caps have a fixed normal. A strafe must never select
                // a different elevation on the far side of the centre ray.
                const int u=room ? center-coord : coord;
                panel=&shelves[panelIndex(half+u,depth,eye.focal)];
            } else if (!alongX && room==2) {
                const int u=coord-shutterCenter;
                if (zEnd==terminal) {
                    panel=&endPanel[panelIndex(half+u,depth,eye.focal,40)];
                } else {
                    // The back of a partition is a separate, readable
                    // elevation when facing back towards the shutter.
#ifdef SHOP_LONGPLAY
                    const auto id=district(zEnd);
                    col.exposure=light::facets[bank].face[id][dz<0][((u>>8)+16)&31];
                    const bool dvd=!bank && id==5 && dz>0;
                    const int x=dvd ? u : u+signs.shift[bank][id];
                    panel=facing(dvd ? dvdOffset : serviceOffset)+panelIndex(half+(dz<0 ? -x : x),depth,eye.focal);
#else
                    const int index=panelIndex(half+(dz<0 ? -u : u),depth,eye.focal,20);
#ifndef SHOP_EXPOSURE
                    panel=&(dz<0 ? returns : fronts)[district(zEnd)][index];
#else
                    const auto id=district(zEnd);
                    col.exposure=light::walls[bank].face[id][dz<0][((u>>6)+64)&127];
                    panel=&(dz<0 ? returns : fronts)[id][index];
#endif
#endif
                }
            } else if (!alongX && zEnd==0) {
#ifdef SHOP_LONGPLAY
                panel=&arcadePanel[panelIndex(half-coord,depth,eye.focal)];
#else
                panel=&arcadeFace.values[panelIndex(half-coord,depth,eye.focal)];
#endif
            } else {
                const int side=room==1 ? dz<0 : dx>0;
                const int along=room==1 ? coord-wall : room==2 ? coord-north : coord;
                const int u=((along*(room==1 ? 683 : 780))>>16)&63;
#ifdef SHOP_LONGPLAY
                const unsigned districtId=room!=2 ? room : bank ? 3+bank :
                    2+(coord-north+shutter.z>=102*256);
#else
                const unsigned districtId=room==2 ? district(coord) : 7+room;
#endif
#ifndef SHOP_EXPOSURE
                tint=(1+side)<<16;
#else
                const auto& strip=light::walls[room==2 ? int(bank) : light::WallLights::roof+room];
#ifdef SHOP_LONGPLAY
                col.exposure=strip.side[side][((along+(room==2 ? shutter.z : 0))>>8)&127];
#else
                col.exposure=strip.side[side][((along+(room==2 ? shutter.z : 0))>>6)&511];
#endif
#endif
                panel=&sides[districtId][distant][side][side ? 63-u : u];
            }
#ifdef STAGE_CAMERA
            // A terminal must not switch panels with the ray tangent.
            if ((!room && !alongX && dz>0) || (room==1 && alongX && dx>0)) {
                int faceU=room ? center-coord : coord;
                audit::wrongPanel |= panel!=&shelves[panelIndex(half+faceU,depth,eye.focal)];
            }
            // Compare the selected column address, not just its pixels.
            // Derive the visible normal from the eye and hit positions,
            // independently of the ray direction used by the renderer.
            if (room==2 && !alongX && zEnd!=north && zEnd!=terminal) {
                const bool reverse=eye.z>zEnd;
                const int column=panelIndex(half+(reverse ? shutterCenter-coord : coord-shutterCenter),
                                            depth,eye.focal,20);
                const int id=zone[clamp((zEnd-north+shutter.z)>>8,128)];
                audit::wrongPanel |= panel!=&(reverse ? returns : fronts)[id][column];
            } else if ((room!=1 && alongX && xEnd!=wall) ||
                       (room==1 && !alongX && (zEnd!=north || coord<shutterCenter-half))) {
                const int id=room==2 ? zone[clamp((coord-north+shutter.z)>>8,128)] : 7+room;
                const bool right=alongX ? eye.x<xEnd : eye.z>zEnd;
                const int origin=room==2 ? north : room ? wall : 0;
                const int column=(((coord-origin)*(room==1 ? 683 : 780))>>16)&63;
                audit::wrongPanel |= panel!=&sides[id][distant][right][right ? 63-column : column];
            }
            const int surface=alongX && xEnd==wall ? int(audit::Arch) :
                              !alongX && zEnd==north ? int(audit::Door) : audit::ArcadeWall+room;
            audit::mark(i,first,limit(next<0 ? bottom : col.projectY(gate.top,scale),gap),
                        surface,depth);
#endif
#ifndef SHOP_EXPOSURE
            const unsigned offset=*panel|tint;
#else
            const unsigned offset=*panel;
#endif
            if (next<0) {
                col.hits[0]=depth|(col.count<<16)|(arches<<24);
                if (!bank && lowFaces[i] && flight::draw(col,lowFaces[i],offset))
                    break;
                if (depth<subjectDepth) col.visible=0;
                col.face(offset,depth,first,limit(bottom,gap));
                break;
            }
            const int lintel=col.projectY(gate.top,scale);
            col.face(offset,depth,first,limit(lintel,gap));
            if (depth<subjectDepth) above=lintel;
            sight[i].lintel[arches++]=depth|(lintel<<16);
            start=lintel;
            room=next;
        }
        if (bank && lowFaces[i]) streetCover(col,lowFaces[i]);
        const RaySpan span={uint8_t(above),uint8_t(col.visible),col.surface};
        runner[i]=span;
        if (pair) runner[i+1]=span;
#ifndef SHOP_EXPOSURE
        packColumn(col.samples,out+columnOffset(i),lowerOffset(i),pair);
#else
        const int offset=(i>>5)*128+((i>>3)&3)*32+(i&7);
#ifdef SYS_GBA
        packColumn(col.samples,out+offset,pair);
#else
        for (int j=0;j<10;++j) {
            auto a=col.samples[j*2], b=col.samples[j*2+1];
            a=(a|(a>>4))&0x00ff00ff;
            b=(b|(b>>4))&0x00ff00ff;
            const int addr=offset+(j>>2)*512+(j&3)*8;
            const auto packed=((a|(a>>8))&65535)|((b|(b>>8))<<16);
            out[addr]=packed;
            // Store both columns now to avoid rereading the first from EWRAM.
            if (pair) out[addr+1]=packed;
        }
#endif
#endif
        if (pair) {
            // Copy only the intersections present on this ray. The
            // stop carries both counts, including the common empty case.
            if (arches) sight[i+1]=sight[i];
            for (int k=col.count;k>=0;--k) col.hits[stride+k]=col.hits[k];
#ifdef STAGE_CAMERA
            for (int y=0;y<80;++y) {
                audit::owner[y][i+1]=audit::owner[y][i];
                audit::distance[y][i+1]=audit::distance[y][i];
            }
#endif
            ++i;
        }
    }
}
}

// Called once per actor, outside the inner ray loop. Keep this projection
// in the turn overlay with the other kernels using the shorter Thumb form.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_OPTIMIZE("Os") int counterEdge(const View& v,int depth) {
    Column col{v,0,{},0,0,80,nullptr,0};
    return col.projectY(railY,col.scale(depth));
}

// BG2 sees a continuous half-turn plus 96 texels of overscan at each
// end. Bank 1 holds the upper clouds, bank 2 the detailed skyline.
// Use only orientation and lens, so walking never pulls distant buildings
// closer. Pick a page such that no row can hit the affine wrap boundary.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
int skyline(const View& v,RenderFrame& frame,LightingFrame& lights,MapDepthFrame& depth,int gradeStart) {
    // These full-width windows and flags are constant within a folded
    // view. A fresh page has winIn=0. The inspector and clearBackdrop
    // both enable WIN0 vertically, so either transition invalidates this
    // page's marker. Every other row field is recomputed below.
    if (frame.window[0].win0V || frame.window[0].winIn!=0x3400) {
        for (int y=0;y<160;++y) {
            auto& window=frame.window[y];
            window.win0H=window.win0V=0;
            window.win1H=240;
            window.win1V=160;
            window.winIn=0x3400;
            frame.flags[y]=1;
        }
    }
    if (v.x>=wall && v.z>=north && !(bank==Street && v.z>=north+27*256)) return 0;
    // The sky and floor share the existing mosaic grid during turns.
    const int mask=~int(v.doubled);
    const int end=limit(gradeStart,v.horizon+4)&mask;
    const unsigned mosaic=v.doubled ? FrontMosaic : 0;
    const int angle=cordicAtan2(v.sine,v.cosine).raw();
    const int step=limit(192,(table.inverse(v.focal)*78+128)>>8);
    const int left=(96<<8)+((angle&32767)<<1)-120*step;
    const int first=192+(angle>>15)*56;
    for (int y=0;y<end;++y) {
        const int t=clamp(48+((((y&mask)-v.horizon)*(step+48))>>8),56);
        auto& a=frame.affine[y];
        a.bg2Pa=step;
        a.bg2Pc=0;
        a.bg2X=left;
        a.bg2Y=(first+t)*256;
        const unsigned bank=t<32 ? 1 : 2;
        lights.rows[y]=__builtin_bit_cast(LightingLine,16u|(bank<<2)|(31u<<8)|(InvalidLightingGroup<<16)|(mosaic<<24));
        depth.rows[y]={32767*256,0};
    }
    return end>0 ? end : 0;
}

// Transparent wall samples reveal a full-resolution affine floor or
// ceiling. Transform each scanline once, using the same rays as the OBJ
// pass. Address the two baked regions in folded world coordinates.
TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) void planes(const View& v,RenderFrame& frame,
                                              LightingFrame& lights,MapDepthFrame& depth,int gradeStart) {
    const unsigned mosaic=v.doubled ? FrontMosaic : 0;
    const bool streetView=bank==Street;
    const int planeTop=streetView ? 512 : ceilingY;
    // Keep the same world anchors in every filter bank. The second
    // hall and street use the west and east edges of the same atlas.
    // 192 rows cover the route, the two-unit apron and the exit cutaway with oblique rays.
    constexpr auto texel=[](int q) { return (13*q)>>3; };
    static_assert(texel(stockEnd+512+12*256)<192*256);
    const int left=streetView ? 232*256-texel(shutterCenter) :
                   bank ? 44*256-texel(shutterCenter) : 148*256-texel(shutterCenter);
    for(int y=skyline(v,frame,lights,depth,gradeStart);y<160;++y) {
        const int dy=y-v.horizon;
        const bool ground=y>=gradeStart;
        const bool roof=dy<0 && !ground;
        const int height=roof ? planeTop-v.y : v.y-floorY;
        const int r=__builtin_abs(dy);
        // Q16 units per pixel. Bound only the singularity inside
        // the wall silhouettes, well beyond the longest sight line.
        constexpr int maxStride=512*256;
        const int stride=ground ? depth.rows[y].frontQ16 :
            r ? limit(maxStride,(height*table.inverse(r)+128)>>8) : maxStride;
        const int d=(stride*v.focal)>>8;
        // Use square texels in every direction, including mid-turn.
        const int x=left+texel(v.x+((v.sine*d)>>12));
        const int w=v.z+((v.cosine*d)>>12);
        const bool far=stride>=32*256;
        const int pitch=texel(stride);
        const int pa=(pitch*v.cosine+524288)>>20;
        const int pc=(524288-pitch*v.sine)>>20;
        auto& a=frame.affine[y];
        a.bg2Pa=pa;
        a.bg2Pc=pc;
        // Looking back up the long descents can expose a horizon
        // sample behind the first atlas row. Extend its edge texel.
        const int z=320*256+texel(w < -512 ? 0 : 512+w);
        a.bg2X=roof*65536+x-120*a.bg2Pa;
        a.bg2Y=z-120*pc;
        const int bank=far ? 0 : stride>=23*256 ? 2-roof : 1+roof;
        int shade=(31*light::fade(d)+64)>>7;
        if (ground) shade=clamp(shade+depth.rows[y].backQ16,32);
        // Store both lighting layers in one word. The only changing fields
        // are BG2's bank and its distance attenuation.
        const uint32_t key=16u|(unsigned(bank)<<2)|(unsigned(shade)<<8)|
                           (InvalidLightingGroup<<16)|(mosaic<<24);
        lights.rows[y]=__builtin_bit_cast(LightingLine,key);
        depth.rows[y]={d*256,0};
        if (v.doubled) {
            frame.affine[y+1]=a;
            lights.rows[y+1]=lights.rows[y];
            depth.rows[y+1]=depth.rows[y];
            ++y;
        }
    }
    frame.affine[160]={};
    frame.window[160]={};
    frame.flags[160]=0;
}

// Actor sorting and mosaic alignment are complete. Use the hardware
// origin and matrix so the mask follows even a shifted or magnified pose.
// Leave the turn overlay loaded for the following scenery pass.
ELBOW_CODE void finishRunner(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan) {
    for (unsigned i=0;i<page.actorCount;++i) {
        auto& o=page.oam[i];
        const unsigned base=(o.attr2&1023)-RunnerTile;
        if (base>18 || (o.attr1>>14)!=3) continue;
        page.gripUV=0;
        const int left=o.attr1&511, top=o.attr0&255;
        const auto* matrix=page.oam+4*((o.attr1>>9)&31);
        RunnerClip clip;
        loadTurn();
        const int x=left+64-(left>=256 ? 512 : 0), y=top+64-(top>128 ? 256 : 0);
        const int a=matrix[0].affine, d=matrix[3].affine;
        projectClip(clip,x,y,a,d);
        runner64::Sight sight{a*(plan.sightX-x),d*(plan.sightY-y)};
        const unsigned pose=runner64::select(base,plan,&page.gripUV,
                                             plan.sightX==-256 ? nullptr : &sight);
        // The scenery repair mask needs axis-aligned source columns.
        // Only turn a free silhouette. A clipped pose keeps its nearest key.
        if (clip.clear && sight.turn) {
            const int b=(-d*sight.turn+128)>>8, c=(a*sight.turn+128)>>8;
            const unsigned id=internMatrix(page,{int16_t(a),int16_t(b),int16_t(c),int16_t(d)});
            if (id<MaxObjAffineMatrices) o.attr1=(o.attr1&~0x3e00u)|(id<<9);
        }
        const runner64::Pose map(pose);
        o.attr2=(o.attr2&~1023u)|streamRunner(page,pose,map,clip);
        if (!clip.clear) {
            const int step=(o.attr0&tonc::ObjMosaic::mask) ? 2 : 1;
            const unsigned previous=page.entryCount;
#ifdef SHOP_TEAM
            const unsigned vault=plan.scene-SpritePlan::vaultPlant;
            if (vault<4 && plan.fullBody && plan.weapon) {
                const unsigned gun=4*plan.playingKane+plan.weapon-1;
                clip.silhouette=runner64::vaultBottom+64*(4*gun+vault);
            }
#endif
            repairRunner(page,map,clip,x,y,a,d,step,plan.overlayEntries);
            if (page.entryCount!=previous) publishRunnerEdges(page,diag,i,previous);
        }
        return;
    }
#if defined(SYS_GBA) && defined(RENDER_BENCHMARK)
    runnerUpload[0]=runnerUpload[1]=0;
#endif
}

// The seller is scenery, with no combat slot, collision or OAM entry.
// Test the same half-resolution openings as an actor, then replace only
#ifndef SHOP_EXPOSURE
// the covered bytes of the already packed wall layer.
#else
// the covered nibbles of the already packed wall layer.
#endif
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2") static void drawVendor(const View& eye,ObjFrame& page,bool hiding) {
    constexpr Point stall=position(2,fishSeller.x,fishSeller.z);
    constexpr int ground=groundAt(fishSeller.z);
    const auto p=eye.relative(stall);
    if (p.z<3*256 || p.z>20*256) return;
    const int scale=(eye.focal*table.scale[(p.z+4)>>3])>>8;
    const int width=limit(12,(scale+8)>>4); // two units wide, doubled pixels
    const int left=60+((p.x*scale+4096)>>13)-width/2;
    if (width<4 || left>=120 || left+width<=0) return;
    const int height=hiding ? (width*14+5)/11 : width*2;
    const int bottom=(eye.horizon+(((eye.y-ground)*scale+2048)>>12))>>1;
    const int top=bottom-height;
    if (bottom<=0 || top>=80) return;
    const auto* art=hiding ? streetlife::hiding : streetlife::vendor;
    const auto* lut=light::ramp(light::local(2,stall.x,stall.z),light::fade(p.z));
    const int du=22*table.inverse(width);
    const int dv=(hiding ? 28 : 44)*table.inverse(height);
    for (int i=left<0 ? 0 : left;i<limit(left+width,120);++i) {
        const auto span=opening(page,i,p.z,0);
        const int first=top<span.top ? span.top : top;
        const int end=limit(bottom,span.bottom);
        if (first>=end) continue;
        const int u=((i-left)*du+du/2)>>16;
        int v=(first-top)*dv+dv/2;
#ifndef SHOP_EXPOSURE
        auto* column=page.words+columnOffset(i);
        const int lower=lowerOffset(i);
#else
        auto* column=page.words+(i>>3)*32+(i&7);
#endif
        for (int y=first;y<end;++y,v+=dv) {
            const unsigned ink=art[v>>16][u];
            if (!ink) continue;
#ifndef SHOP_EXPOSURE
            auto* row=reinterpret_cast<uint8_t*>(column+bandOffset(y,lower));
            row[y&7]=lut[ink];
#else
            auto& word=column[(y>>5)*512+((y>>3)&3)*8];
            const int shift=(y&7)*4;
            word=(word&~(15u<<shift))|(unsigned(lut[ink])<<shift);
#endif
        }
    }
}

#ifndef SHOP_EXPOSURE
// Each mount shares a 24-row front and return. The texel size
// is a power of two in Q8. The back abuts a solid partition.
struct Mount {
    Point anchor; // left edge at the wall, facing -Z
    int bottom;
    const uint8_t* ink;
    int width=32, depth=16, shift=4;
};
constexpr auto meterWall=level::cameraPath::street[5];
constexpr Mount streetUnit{position(2,4*256,meterWall.z0),
    groundAt(meterWall.z0)+6*256,condenser,32,16,5};
constexpr Mount cafeSign{position(2,-768,partitions[1].z0),
    groundAt(partitions[1].z0)+6*256+64,lightbox,32,16,5};
constexpr auto fishStall=level::cameraPath::market[4];
constexpr Mount fishSign{position(2,-2*256,fishStall.z0),
    groundAt(fishStall.z0)+6*256,awning,64,24,4};
static_assert(sizeof(awning)==(64+24)*24+64*24);
static_assert(sizeof(condenser)==(32+16)*24+32*16 && sizeof(lightbox)==sizeof(condenser));

// Project a fixture in EWRAM. Only the loops touching every visible
// texel need to run in the turn overlay.
struct MountStripe {
    uint32_t* column;
    int lower;
    const uint8_t* face;
    const uint8_t* lut;
    int seam,bottom,cut;
    bool pair;
};
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) static void paintMount(
        const Mount& m,const MountStripe& strip,int y,int dv,Ray ray,Point origin,int d,int step,int top) {
    const auto& [column,lower,face,lut,seam,bottom,cut,pair]=strip;
    int v=(y-top)*dv+dv/2;
    for (;y<limit(seam,cut);++y,v+=dv) {
        auto* dst=reinterpret_cast<uint8_t*>(column+bandOffset(y,lower))+(y&7);
        const auto ink=lut[face[v>>16]];
        *dst=ink;
        if (pair) dst[8]=ink;
    }

    // Interpolate the footprint across the narrow underside strip.
    if (bottom<=seam) return;

    for (;y<limit(bottom,cut);++y) {
        const int t=d+(((2*(y-seam)+1)*step)>>17);
        const int a=(ray.xAt(t)-origin.x)>>m.shift, b=(ray.zAt(t)-origin.z)>>m.shift;
        if (unsigned(a)<unsigned(m.width) && unsigned(b)<unsigned(m.depth)) {
            auto* dst=reinterpret_cast<uint8_t*>(column+bandOffset(y,lower))+(y&7);
            const auto ink=lut[m.ink[(m.width+m.depth)*24+m.depth*a+b]];
            *dst=ink;
            if (pair) dst[8]=ink;
        }
    }
}

#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2") static void mounted(const View& e,ObjFrame& page,int inv,const Mount& m) {
    const int w=m.width<<m.shift, depth=m.depth<<m.shift;
    const int left=m.anchor.x-e.x, right=left+w;
    const int back=m.anchor.z-e.z, front=back-depth;
    if (back<=0 || front>24*256) return;
    int begin=120,end=0,nearest=48*256,farthest=0;
    for (int j=0;j<4;++j) {
        const auto p=e.relative({m.anchor.x+(j&1)*w,m.anchor.z-((j>>1)*depth)});
        if (p.z<256 || p.z>48*256) return;
        nearest=limit(nearest,p.z);
        if (farthest<p.z) farthest=p.z;
        const int scale=(e.focal*table.scale[(p.z+4)>>3])>>8;
        const int edge=60+((p.x*scale+4096)>>13);
        begin=limit(begin,edge-1);
        if (end<edge+1) end=edge+1;
    }
    // When the camera is tucked against the sign, even the most
    // distant underside corner can be entirely above the display.
    if (e.y<m.bottom && (m.bottom-e.y)*e.focal>(e.horizon+2)*farthest) return;
    begin=begin<0 ? 0 : begin;
    end=limit(120,end);
    if (begin>=end) return;
    const int level=light::local(2,m.anchor.x,m.anchor.z);
    // Looking squarely at a fixture from within its width, all rays
    // enter at the front plane. Only their exit can hit a short end.
    const bool square=!e.sine && e.cosine==4096 && left<=0 && right>=0;
    for (int i=begin;i<end;++i) {
        const bool pair=!(i&1) && paired(i,e.rayEdge) && i+1<end;
        if (int(page.portal.words[i*stride]&65535)+32<nearest) continue;
        const int q=((2*i-119)*inv)>>8;
        int dx=q,dz=256,d=front,far=back;
        bool side=false;
        if (!square) {
            dx=(e.sine*256+e.cosine*q)>>12;
            dz=(e.cosine*256-e.sine*q)>>12;
            if (dz<=0 || (left>0 && dx<=0) || (right<0 && dx>=0)) continue;
            const int zIn=front>0 ? rayLength(front,dz) : 0;
            const int xIn=left>0 ? rayLength(left,dx) : right<0 ? rayLength(-right,dx) : 0;
            side=xIn>zIn;
            d=side ? xIn : zIn;
            far=rayLength(back,dz);
        }
        far=limit(far,rayLength(dx>0 ? right : -left,dx));
        if (d<256 || d>=far || far>48*256) continue;
        const auto span=opening(page,i,d,0);
        const int u=side ? (((dz*d)>>8)-front)>>m.shift : (((dx*d)>>8)-left)>>m.shift;
        if (span.top>=span.bottom || unsigned(u)>=unsigned(side ? m.depth : m.width)) continue;
        const int scale=(e.focal*table.scale[(d+4)>>3])>>8;
        const int farScale=(e.focal*table.scale[(far+4)>>3])>>8;
        const int dy=e.y-m.bottom;
        const int top=(e.horizon+(((dy-(24<<m.shift))*scale+2048)>>12))>>1;
        const int seam=(e.horizon+((dy*scale+2048)>>12))>>1;
        const int bottom=(e.horizon+((dy*farScale+2048)>>12))>>1;
        if (seam<=top || (bottom<=span.top && seam<=span.top) || top>=span.bottom) continue;
        const auto* lut=light::ramp(level,light::fade(d));
        auto* column=page.words+columnOffset(i);
        const int lower=lowerOffset(i);
        const auto* face=m.ink+24*(side ? m.width+u : u);
        const int dv=24*table.inverse(seam-top);
        const MountStripe strip{column,lower,face,lut,seam,bottom,span.bottom,pair};
        const int step=bottom>seam ? (far-d)*table.inverse(bottom-seam) : 0;
        paintMount(m,strip,top<span.top ? span.top : top,dv,{dx,dz},{left,front},d,step,top);
        if (pair) ++i;
    }
}
#endif

PROJECT_CODE static void jambs(const View& e,ObjFrame& page,int inv,int subject,bool rear) {
    // Local u increases to the right when approaching each aperture.
    // Expose the inside of the frame only, without narrowing the opening.
    const int u=rear ? e.x-shutterCenter : center-e.z;
    const int v=rear ? north-e.z : wall-e.x;
    static_assert(shutter.right==gate.right && shutter.left==gate.left);
    constexpr int lip=64;
    if (__builtin_abs(u)>5*256) return;
    const int facing=rear ? e.cosine : e.sine;
    if (!facing || (v>0)!=(facing>0)) return;
    Projector p{e,inv,{},{}};
    p.init();
    for (int side=-1;side<=1;side+=2) {
        int across=side*gate.right-u;
        if (side*across<=0) continue;
        // Only the half behind the visible facade can be seen. Limit the
        // reveal at grazing angles so it stays inside the actor clearance.
        const int sign=v>0 ? 1 : -1;
        const int run=limit(lip,__builtin_abs(v)>>3);
        const int near=side==sign ? v : v+sign*run;
        const int far=side==sign ? v+sign*run : v;
        Point a=rear ? Point{across,far} : Point{far,-across};
        Point b=rear ? Point{across,near} : Point{near,-across};
        int lo=0,hi=120;
        if (!p.clip(a,lo,hi) || !p.clip({-b.x,-b.z},lo,hi)) continue;
        for (int next=lo;next<hi;) {
            const int i=next;
            const bool pair=paired(i,e.rayEdge);
            next+=1+pair;
            const Ray r=p.ray(i);
            const int tangent=rear ? r.dx : -r.dz;
            if (side*tangent<=0) continue;
            int d=rayLength(__builtin_abs(across),tangent);
            if (d<24 || d>22*256) continue;
            const auto span=opening(page,i,d,0);
            if (!span.bottom) continue;
            int scale=(e.focal*table.scale[(d+4)>>3])>>8;
            int top=(e.horizon+(((e.y-gate.top)*scale+2048)>>12))>>1;
            int bottom=(e.horizon+(((e.y-floorY)*scale+2048)>>12))>>1;
            int y=top<span.top ? span.top : top;
            int end=limit(bottom,span.bottom);
            if (end<=y) continue;
            const auto* lut=light::ramp(side>0 ? 98 : 79,light::fade(d));
            int edge=__builtin_abs((rear ? r.zAt(d) : r.xAt(d))-v);
            int shade=edge>=lip-14 ? 7 : edge<24 ? 3 : 5;
            auto& stop=page.portal.words[i*stride];
            stop=(stop&0xffff0000)|d;
            if (d<subject) runner[i].bottom=0;
            if (pair) {
                page.portal.words[(i+1)*stride]=stop;
                runner[i+1]=runner[i];
            }
            const unsigned ink=lut[shade];
#ifndef SHOP_EXPOSURE
            auto* column=page.words+columnOffset(i);
            int lower=lowerOffset(i);
#else
            auto* column=page.words+(i>>3)*32+(i&7);
#endif
            while (y<end) {
                int n=limit(end-y,8-(y&7));

#ifndef SHOP_EXPOSURE
                auto* dst=reinterpret_cast<uint8_t*>(column+bandOffset(y,lower));
                if(n==8) {
                    uint32_t fill=ink*0x01010101u;
                    reinterpret_cast<uint32_t*>(dst)[0]=fill;
                    reinterpret_cast<uint32_t*>(dst)[1]=fill;
                    if (pair) {
                        reinterpret_cast<uint32_t*>(dst)[2]=fill;
                        reinterpret_cast<uint32_t*>(dst)[3]=fill;
                    }
                } else for (int k=0;k<n;++k) { dst[(y&7)+k]=ink; if (pair) dst[(y&7)+k+8]=ink; }
#else
                auto& word=column[(y>>5)*512+((y>>3)&3)*8];
                const unsigned mask=(~0u>>(32-n*4))<<((y&7)*4);
                word=(word&~mask)|((ink*0x11111111u)&mask);
                if (pair) *(&word+1)=word;
#endif
                y+=n;
            }
        }
    }
}

#ifndef SHOP_LONGPLAY
// Bank 1 holds four 112 x 64 patches, centered on the three aisles
// and the zinc walkway. Keep a whole line on the base level if it
// crosses a patch boundary during a turn. The other levels share joints.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2") static void nearFloor(RenderFrame& frame,const LightingFrame& lights) {
    const int region=bank==Street ? 3 : bank==Hall ? 1 :
        frame.affine[159].bg2Y<360*256 && frame.affine[159].bg2X<128*256 ? 0 : 2;
    constexpr int origin[]={72,16,120,200};
    const int base=origin[region]*256;
    const int left=(288+112*(region&1))*256;
    const int top=(64+64*(region>>1))*256;
    for (int y=159;y>=128 && lights.rows[y].front.bank==1;--y) {
        auto& a=frame.affine[y];
        const int u=a.bg2X-base, v=(a.bg2Y-16*256)&(32*256-1);
        if (unsigned(u)>=56*256 || unsigned(u+239*a.bg2Pa)>=56*256 ||
            unsigned(v+239*a.bg2Pc)>=32*256) continue;
        a.bg2Pa*=2;
        a.bg2Pc*=2;
        a.bg2X=left+2*u;
        a.bg2Y=top+2*v;
    }
}
#endif

PROJECT_CODE void draw(const View& camera,int subjectDepth,ObjFrame& page,RenderFrame& frame,
                        LightingFrame& lights,MapDepthFrame& depth,bool vendorHiding) {
    loadTurn();
    View eye=camera;
    const int inv=fixedRatioQ16(1,eye.focal);
    // Share the turn mosaic on the floor and pair the wall rays.
    const int dx=eye.x-kitchen::corner.x, dz=eye.z-kitchen::corner.z;
    const bool nearFlight=!bank && unsigned(dz+20*256)<kitchen::width+26*256 &&
        (eye.climbing || (dx<kitchen::end && dz<kitchen::width &&
        ((dx>=0 || eye.sine>=0) && (dz>=0 || eye.cosine>=0))));
    if (nearFlight) eye.doubled=true;
#ifndef SHOP_LONGPLAY
    const int aisleZ=eye.z+shutter.z-north;
    if (bank==Hall && !(eye.cutaway&(1u<<counterSlot)) &&
        aisleZ>=produce.z0-8*256 && aisleZ<produce.z1+8*256 &&
        (eye.sine || (eye.cosine>0 ? aisleZ<produce.z1 : aisleZ>produce.z0)))
        eye.doubled=true;
#endif
    planes(eye,frame,lights,depth,projectGrades(eye,depth));
#ifndef SHOP_LONGPLAY
    if (!eye.doubled && (!eye.sine || !eye.cosine)) nearFloor(frame,lights);
#endif
    if (trim.count) trimFloor(frame,lights);
#ifndef SHOP_EXPOSURE
    const auto& mount=bank==Street ? streetUnit : bank==Hall ? fishSign : cafeSign;
    if (unsigned(mount.anchor.z-eye.z)<14*256) eye.doubled=true;
#endif
    eye.rayEdge=eye.doubled ? 54 : outerRays;
    const int z=eye.z+shutter.z-north;
    if (nearFlight) eye.rayEdge=60;
#ifdef SHOP_LONGPLAY
    // Keep 24 central columns independent on straight Stockroom views.
    else if (!bank && !eye.doubled) eye.rayEdge=48;
#endif
    unsigned low=lowMask()&~eye.cutaway;
    if (bank==Street) {
        // All bays run across the street. Far down the street the long
        // face is dominant. Keep the full end-on view across the road.
        for (int i=0;i<carCount;++i) {
            const auto& b=streetBays[i];
            const int distance=__builtin_abs((b.z0+b.z1)/2-z);
            carDetail[i]=clamp((18*256-distance)>>2,257);
        }
        if (z>=48*256 && z<96*256) eye.rayEdge=60;
    } else if (low) {
        // Both approaches can fill the view with cap and facing. On
        // straight runs skip the low sweep once the box is behind us.
        if (!eye.sine && (eye.cosine>0 ? z>=produce.z1 : z<=produce.z0)) low=0;
        else if (z>=produce.z0-14*256 && z<produce.z1+14*256) eye.rayEdge=60;
    }
    if (bank) {
        // Straight sweeps stop at the first occupied slot. Turning
        // sweeps already replace farther faces per layer, back to front.
        if (low && !eye.sine && __builtin_abs(eye.cosine)==4096) {
            auto layer=eye;
            layer.cutaway|=uint8_t(~low);
            projectPartitions(layer,inv);
            __builtin_memcpy(lowFaces,stops,sizeof(stops));
            eye.cutaway|=low;
        } else __builtin_memset(lowFaces,0,sizeof(lowFaces));
    }
    // A ray can enter the foot and leave through the open side or vice
    // versa. Project the aisle behind those rays before clipping the slope.
    if (nearFlight && !eye.cutRoom && !(eye.cutaway&(1u<<kitchen::slot)) &&
        (dz>=0 || (dx>=0 && dz>=partitions[kitchen::slot-1].z1-kitchen::host.z0)))
        eye.climbing=true;
    if (eye.climbing) eye.cutaway|=1u<<kitchen::slot;
    projectPartitions(eye,inv);
    if (!bank) flight::prepare(eye);
    const int origin=eye.cutRoom ? eye.cutRoom-1 : eye.x<wall ? 0 : eye.z<north ? 1 : 2;
    const bool through=origin==0 && eye.sine==4096 && !eye.cosine &&
        eye.z>=nearJamb && eye.z<farJamb && (eye.x>=counterX || eye.z>=counterZ);
#ifndef SHOP_EXPOSURE
    // Keep the side lookups in fast memory throughout the wall pass.
    alignas(4) uint8_t sideInk[sizeof(light::sideInk)];
    __builtin_memcpy(sideInk,light::sideInk,sizeof(sideInk));
    rasterElbow(eye,subjectDepth,page,inv,origin,through,sideInk);
    if (origin==2 && !eye.cutRoom)
        mounted(eye,page,inv,mount);
#else
    rasterElbow(eye,subjectDepth,page,inv,origin,through);
#endif
    // The special eastbound arch view and cutaways use their own clipping.
    // Only project the near side faces of the two stock openings.
    if (!bank && !eye.cutRoom && !through) {
        if (origin!=2 && __builtin_abs(eye.x-wall)<4*256) jambs(eye,page,inv,subjectDepth,false);
        if (origin!=0 && __builtin_abs(eye.z-north)<4*256) jambs(eye,page,inv,subjectDepth,true);
    }
    if (bank==Hall) drawVendor(eye,page,vendorHiding);
}
#undef PROJECT_CODE
}
#endif
