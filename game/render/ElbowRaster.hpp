#pragma once
// Included by the turn overlay only. The local projection shares the BSP
// gates, rails, room elevations and OBJ stream with the inspection view.
#include "Elbow.hpp"
#include "Workspace.hpp"
#include "Buffers.hpp"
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
EWRAM_SCRATCH RaySpan runner[120];
EWRAM_SCRATCH Sight sight[121];
EWRAM_BSS bool fullPairs;
namespace {
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail+northWidth && farJamb<endWall);

// Compare logical column addresses in the editor even when two panels
// share their texels. Only resolve a byte offset when drawing a stripe.
using namespace generated::assets::walls;
struct Tables {
    uint16_t scale[1537]{};
    constexpr Tables() {
        for (int i=4;i<=1536;++i) scale[i]=(131072+i/2)/i;
    }
    // scale[2*i] rounds to the same reciprocal. Only 1 exceeds a halfword.
    constexpr int inverse(int i) const { return i==1 ? 65536 : scale[2*i]; }
};
#ifdef SHOP_LONGPLAY
// The affine units occupy both BG fetch slots on a split page.
// Publication restores the cached table if the last OBJ pass used it.
// Actors own it again only after all scenery projections are complete.
static_assert(sizeof(Tables)<=(FragmentWords-frames::scaleStart)*4);
const auto& table=*reinterpret_cast<const Tables*>(frames::scaleCache);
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
// Unsigned Q32 phase wraps at the end of a whole column. Keep the
// row shift immediate in both the six- and seven-bit sampling kernels.
template<int Shift, int Nibble=-1>
__attribute__((always_inline)) inline void sampleRows(uint8_t* dst, const uint8_t* src,
                                                     unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef SYS_GBA
    // Limit the unroll to the available space in each overlay.
    constexpr int group=Shift==25 ? 2 : 4;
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
#ifndef SHOP_LONGPLAY
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count,const uint8_t* lut) {
    sampleRows<26>(dst,src,v,dv,count,lut);
}
#endif
// Select both the row shift and nibble once per visible span. A packed
// sample needs one extra ARM instruction, so its unrolled stride is 20 bytes.
// Keep the compact stripe decoder resident. Its relocated load image
// backs scratch RAM and the turn overlay has fewer bytes to copy.
#if !defined(SYS_GBA) || !defined(SHOP_LONGPLAY)
TURN_CODE
#endif
__attribute__((noinline)) void fineStripe(uint8_t* dst, unsigned offset,
                                                   unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef SHOP_LONGPLAY
    const auto* src=offset&32768 ? hallInk+(offset&32764) : salesInk+(offset&~3u);
#else
    const auto* src=offset&4 ? hallInk+(offset&~7u) : facadeInk+((offset&0xfff0u)<<2);
#endif
    if (offset&1) {
        if (offset&2) sampleRows<25,1>(dst,src,v,dv,count,lut);
        else sampleRows<25,0>(dst,src,v,dv,count,lut);
    } else {
        if (offset&2) sampleRows<26,1>(dst,src,v,dv,count,lut);
        else sampleRows<26,0>(dst,src,v,dv,count,lut);
    }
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
constexpr int lidIndex(int slot) {
    return slot==counterSlot ? 0 : slot==deliverySlot ? 1 : 2;
}
// These are the only two lid inks consumed by the folded raster.
// Resolve the light ramp while building the table, including grade
// zero for any material without a market light sample.
struct LidShades {
    uint8_t boxes[2][65]{};
    constexpr LidShades() {
        for (int lid=0;lid<2;++lid) {
            const int color=lid ? 14 : 10;
            for (auto& ink:boxes[lid]) ink=light::ink[color];
            for (int slot=0;slot<int(sizeof(partitions)/sizeof(partitions[0]));++slot) {
                if (!(level::cameraPath::marketMask&(1u<<slot)) || lidIndex(slot)!=lid) continue;
                const auto& b=level::cameraPath::market[slot];
                const int level=light::aisles[0].levels[(b.z0+b.z1)>>9];
                for (int i=0;i<=64;++i) {
                    const int grade=light::grade[(level*light::gain[i]+64)>>7]>>4;
                    boxes[lid][i]=light::ink[grade*16+color];
                }
            }
        }
    }
};
constexpr LidShades shades{};

struct Column {
    const View& eye;
    int recip;
    uint32_t samples[20];
    int subjectDepth,subjectEdge,visible;
    uint32_t* hits;
    int count;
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
    // The far edge of the centred chart can be over 128 units
    // away. A one-tick ray component needs the full unsigned product.
    int inverseX=0, inverseZ=0;
    // Both entry and exit use the reciprocals already computed by the
    // wall pass. The signed plane selects an X side or a Z front.
    __attribute__((always_inline)) int faceDepth(int plane) const {
        if (plane<0) return ray.dx ? (__builtin_abs(-plane-eye.x)*inverseX+128)>>8 : 65535;
        return ray.dz ? (__builtin_abs(plane-eye.z)*inverseZ+128)>>8 : 65535;
    }
    __attribute__((always_inline)) int boxRun(int x,int z,int width,int depth) const {
        const int tx=ray.dx ? ((ray.dx<0 ? x : width-x)*inverseX+128)>>8 : 65535;
        const int tz=ray.dz ? ((ray.dz<0 ? z : depth-z)*inverseZ+128)>>8 : 65535;
        return limit(tx,tz);
    }
    unsigned prepared=0;
    int column=0,bottom=80,front=80,farFloor=0;

#ifndef SHOP_EXPOSURE
    const uint8_t* sides=nullptr;
#endif /* ! SHOP_EXPOSURE */
    // Each lid material needs just one distance ramp per view.
#ifdef SYS_GBA
    __attribute__((target("thumb"),section(".iwram3")))
#endif
    GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void prepare(int plane,int lid,uint8_t* row) {
        const int h=(eye.y-plane)*eye.focal>>8;
        for (int i=bound(eye.horizon>>1);i<80;++i) {
            const int dy=2*i+1-eye.horizon;
            const unsigned depth=dy>0 ? (h*table.inverse(dy)+16384)>>15 : 64;
            const int index=depth<64 ? depth : 64;
            row[i]=shades.boxes[lid][index];
        }
    }
    GBA_OPTIMIZE("O2")
    TURN_CODE __attribute__((noinline)) void face(unsigned offset,int d,int lo,int hi) {
        if (lo>=hi) return;
        const int step=(d*recip)>>8;
        int t=(ceilingY-eye.y+base-floorY)*102+(2*lo+1-eye.horizon)*step;
#ifndef SHOP_EXPOSURE
        const int z=eye.z+ray.zAt(d)+94*256;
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
};

#ifdef SYS_GBA
#define PROJECT_CODE GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb")))
#else
#define PROJECT_CODE
#endif
struct Bearing { int16_t dx,dz; };
EWRAM_SCRATCH Bearing bearings[120];
struct Projector {
    const View& eye;
    int inv;
    Ray first,last;
    // Compute the two boundary rays once using the same ARM helper
    // for partitions and exposed opening edges.
#ifdef SYS_GBA
    __attribute__((section(".iwram6"),target("arm"),noinline))
#endif
    GBA_OPTIMIZE("Os") void init() {
        first=ray(0);
        last=ray(119);
        if (eye.rayEdge!=60 || (eye.sine && eye.cosine)) {
            const int step=eye.rayEdge==60 ? 2 : 1;
            for (int j=step;j<120-step;j+=step) {
                const auto r=ray(j);
                bearings[j]={int16_t(r.dx),int16_t(r.dz)};
            }
        }
    }
    __attribute__((always_inline)) Ray ray(int i) const {
        const int sample=paired(i,eye.rayEdge) ? 2*(i&~1)+1 : 2*i;
        const int q=((sample-119)*inv)>>8;
        return {(eye.sine*256+eye.cosine*q)>>12,(eye.cosine*256-eye.sine*q)>>12};
    }
    // Test the actual quantized raster rays. Each edge defines a half
    // space with at most one transition over this field of view.
    static int cross(Ray ray,Point p) { return ray.dx*p.z-ray.dz*p.x; }
#ifdef SYS_GBA
    __attribute__((section(".iwram6"),target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
    bool clip(Point p,int& lo,int& hi) const {
        const bool left=cross(first,p)>=0;
        if (left==(cross(last,p)>=0)) return left;
        const int step=eye.rayEdge==60 ? 2 : 1;
        int a=0,b=120-step;
        if (step==2 && (!eye.sine || !eye.cosine)) {
            int gain=eye.sine ? p.x : p.z,offset=eye.sine ? p.z : -p.x;
            if (eye.sine+eye.cosine<0) { gain=-gain; offset=-offset; }
            while (b-a>2) {
                const int mid=((a+b)>>1)&~1;
                const int q=((2*mid-118)*inv)>>8;
                if (left==(gain*q+256*offset>=0)) a=mid;
                else b=mid;
            }
        } else while (b-a>step) {
            const int mid=((a+b)>>1)&-step;
            const auto r=bearings[mid];
            if (left==(r.dx*p.z>=r.dz*p.x)) a=mid;
            else b=mid;
        }
        if (left) hi=limit(hi,b);
        else if (lo<b) lo=b;
        return lo<hi;
    }
};

#include "SalesFloor.hpp"
#include "StockAccents.hpp"
#include "MiddleHall.hpp"

GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,int subjectDepth,
        ObjFrame& page,int inv
#ifndef SHOP_EXPOSURE
        ,const uint8_t* sideInk
#endif
        ) {
    Column col{eye,(inv*102+128)>>8,{},subjectDepth,0,80,nullptr,0};
#ifndef SHOP_EXPOSURE
    col.sides=sideInk;
#endif /* ! SHOP_EXPOSURE */
    auto* out=page.words;
    col.room=2;
    const int x=eye.x-shutterCenter,z=eye.z-north+shutter.z;
    const int signZ=z<eastAt(27) ? p12 : -21*256;
    const int signDepth=__builtin_abs(z-signZ);
    Drapes fabric;
    fabric.prepare(col,z);
    Flight flight;
    flight.prepare(x,z);
    unsigned active=0;
    for (int i=0;i<120;++i) {
        // Use the same sample for paired color and guard masks.
        const bool pair=paired(i,eye.rayEdge);
        const int q=((2*i+int(pair)-119)*inv)>>8;
        const int dx=(eye.sine*256+eye.cosine*q)>>12;
        const int dz=(eye.cosine*256-eye.sine*q)>>12;
        const Ray ray{dx,dz};
        col.ray=ray;

        // Opposing counters can occupy the same depth interval.
        // Fetch each reciprocal once for all of those intersections.
        const int ix=table.inverse(__builtin_abs(dx)), iz=dz==256 ? 256 : table.inverse(__builtin_abs(dz));
        col.inverseX=ix;
        col.inverseZ=iz;
#pragma GCC unroll 20
        for (int j=0;j<20;++j) col.samples[j]=0;
#ifdef STAGE_CAMERA
        audit::mark(i,0,80,audit::Plane,0);
#endif
        col.hits=page.portal.words+i*stride;
        col.count=0; col.column=i; col.bottom=col.front=80; col.farFloor=0;

        col.visible=80;
        // A cutaway may start outside the room. The face in the
        // direction of travel is the far boundary, never the near jamb.
        unsigned ax=opaque[1][i],az=opaque[0][i];
        const int gapX=ax==~0u ? __builtin_abs((dx>0 ? rightEdge : leftEdge)-x) : int(ax>>3);
        const int gapZ=az==~0u ? __builtin_abs((dz>0 ? exitEdge : rearEdge)-z) : int(az>>3);
        const int sx=dx ? (unsigned(gapX)*ix+128)>>8 : 65535;
        const int sz=dz ? (unsigned(gapZ)*iz+128)>>8 : 65535;
        int stop=limit(sx,sz);
        bool side=sx<sz;
        unsigned block=side ? ax : az;
        bool pier=block!=~0u && (block&1);
        Hit hits[8];
        int count=0;
        unsigned start=sight[i].extra[0];
        if (start) {
            unsigned last=start;
            while (distances[last].next) last=distances[last].next;
            distances[last].next=active;
            active=start;
        }
        unsigned prev=0;
        for (unsigned key=active;key;) {
            auto f=distances[key];
            if (i>=f.end) {
                if (prev) distances[prev].next=f.next;
                else active=f.next;
                key=f.next;
                continue;
            }
            prev=key;
            const bool across=!(key&1);
            const int id=(key-1)>>1;
            key=f.next;
            const int d=(unsigned(f.offset)*(across ? ix : iz)+128)>>8;
            if (d>=stop) continue;
            int k=count++;
            while (k && hits[k-1].d>d) { hits[k]=hits[k-1]; --k; }
            hits[k]={uint16_t(d),uint8_t(id),across};
        }
        col.hits[0]=stop;
        if (stop<subjectDepth) col.visible=0;
        const int scale=col.scale(stop);
        const int first=col.projectY(eye.roof,scale);
        // The reciprocal rounds depth for projection. It must not
        // move neighbouring samples to opposite sides of a material
        // boundary. Use the exact plane on the wall's normal axis.
        const int wallZ=z+(side ? ray.zAt(stop) : dz<0 ? -gapZ : gapZ);
        const int wallX=x+(!side ? ray.xAt(stop) : dx<0 ? -gapX : gapX);
        if (!side && az==~0u && dz>0 && wallX<northAt(70) && wallX>northAt(73))
            block=4; // East service gate opposite the fenced west arm.
        int end=col.projectY(eye.deck,scale);
        if (count) end=paintBoxes(col,hits,count,end);
        // Reject same-floor rays before entering the stair overlay.
#ifndef SHOP_LONGPLAY
        // On a straight descent the cached projection is common
        // to all rays. Once the entire flight is below the viewport,
        // rays reaching the landing only need its wall intersection.
        if (flight.axis==1 && eye.cosine==4096 && flight.saved<0 &&
            flight.edges[0]==80 && wallZ>p12+15*treadRun-96)
            end=limit(col.bottom,col.farFloor ? col.farFloor : col.projectY(lidY,scale));
        else
#endif
        if (flight.axis ? (flight.axis==1 ? (z<eastAt(24) || wallZ<eastAt(24)) :
                flight.axis==2 ? ((x<p08 && wallX>northAt(55)) || (x>=northAt(55) && wallX<p08) ||
                                  wallZ<eastAt(24)) :
                (x<northAt(88) || wallX<northAt(88))) :
            ((z>=stairStart && wallZ<landing) || (wallZ>=stairStart && z<landing)))
            end=stairs(col,wallX,wallZ,end,flight,scale);
        // Texture V belongs to the wall. A moving eye crossing a
        // stair nose must never move the CRT bezels or neon tubes.
        col.base=wallZ>=stairStart || wallX<p08 ? lidY : floorY;
        const int along=side ? wallZ+(wallZ<p07 ? 94*256 : 64*256) : wallX;

        const int u=((along*(pier ? 1748 : 780))>>16)&63;
        const int winding=side ? dx>0 : dz<0;
        const int tex=winding ? 63-u : u;
#ifdef SHOP_LONGPLAY
        unsigned panel=((tex>>1)<<6)|((tex&1)<<1);
        if (wallZ>=p07) panel|=32768;
        if (wallZ>=p09) panel+=2048;
        if (block!=~0u && (block&6)) panel=32768u|(panel&2047u)|((block&6)==2 ? 0 : (block&6)==4 ? 6144 : 4096);
#else
        unsigned panel=wallZ>=p07 ? ((tex>>1)<<6)|((tex&1)<<1)|4 :
                       sides[pier ? 4 : 5][stop>eye.focal*32][winding][tex];
        if (wallZ>=p09) panel+=pier ? 2048 : 4096;
        if (block!=~0u && (block&6))
            panel=((tex>>1)<<6)|((tex&1)<<1)|4|((block&6)==2 ? 10240 : (block&6)==4 ? 8192 : 6144);
#ifndef SHOP_EXPOSURE
        panel|=(block!=~0u && (block&6) ? ((block&6)==6 ? 3u : 1u) :
                wallZ>=p09 && pier ? 1u : pier || wallZ>=p07 ? 3u : 1u+winding)<<16;
#endif
#endif
#ifdef SHOP_EXPOSURE
        col.exposure=light::walls[0].side[winding][((along>>8)&127)]+14;
#endif
        if (side && ax==~0u && dx<0) marketView(col,stop,wallZ,end);
        else col.face(panel,stop,first,end);
        if ((z<fabric.hi && wallZ>fabric.lo) || (z>fabric.lo && wallZ<fabric.hi))
            awning(col,x,z,wallZ,fabric);
        if (eye.header && (eye.sine ?
            (z<signZ ? wallZ>=signZ : wallZ<=signZ) :
            signDepth<stop && unsigned(x+ray.xAt(signDepth)+(signZ==p12 ? 49 : 9)*256)<8*256)) marquee(col);
        constexpr int above=0;
        const RaySpan span={uint8_t(above),uint8_t(col.visible),{}};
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
            if (col.count>=stride) sight[i+1]=sight[i];
            for (int k=limit(col.count,stride-1);k>=0;--k) col.hits[stride+k]=col.hits[k];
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
TURN_CODE GBA_OPTIMIZE("Os") int counterEdge(const View& v,int depth) {
    Column col{v,0,{},0,0,80,nullptr,0};
    return col.projectY(lidY,col.scale(depth));
}

// WIN1 normally owns the full width. Restore just the old split rows
// that the next pass will not overwrite. Row zero marks the page for DMA.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
void floorWindows(RenderFrame& frame,int first) {
    auto& head=frame.window[0];
    if (!head.win0V && head.winIn==0x3400) return;
    const bool previous=head.winIn==0x3438;
    for (int y=previous ? first-1 : 159;y>=0;--y) {
        auto& w=frame.window[y];
        if (previous && !w.win0V) break;
        w={0,240,0,160,0x3400};
        frame.flags[y]=1;
    }
    if (previous && first) { head={0,240,0,160,0x3400}; frame.flags[0]=1; }
}

struct PlaneShade {
    uint8_t level[65]{};
    constexpr PlaneShade() {
        for (int i=0;i<65;++i) level[i]=(31*light::gain[i]+64)>>7;
    }
};
#ifdef SYS_GBA
__attribute__((section(".iwram")))
#endif
inline constexpr PlaneShade planeShade{};

// The two landings can share a scanline when looking across a
// flight. The upper lip projects to a line. Its horizontal position
// advances by a fixed amount for each row below the horizon.
struct LandingSplit {
    int edge,step,low,high;
    bool right;
};
// Transparent wall samples reveal a full-resolution affine floor or
// ceiling. Transform each scanline once, using the same rays as the OBJ
// pass. Address the two baked regions in folded world coordinates.
TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) void planes(const View& v,RenderFrame& frame,
                                              LightingFrame& lights,MapDepthFrame& depth,LandingSplit* back) {
    const bool streetView=bank==Street;
    const bool upper=v.deck>=lidY;
    const int base=v.deck;
    // Looking down a full flight, resume the affine paving at its foot.
    // The near floor and the intervening treads meet at the first nose.
    const int apron=v.apron,split=v.split;
    const int planeTop=streetView ? 512 : v.roof;
    const bool entry=upper && v.z+shutter.z-north<eastAt(36);
    // The long view up the service passage is visible before the
    // camera turns the corner. Keep its far end inside the 256 texels.
    const bool service=v.z+shutter.z-north>eastAt(84) && v.x-shutterCenter<northAt(50);
    // Keep the same world anchors in every filter bank. The second
    // hall and street use the west and east edges of the same atlas.
    // 192 rows cover the route, the two-unit apron and the exit cutaway with oblique rays.
    constexpr auto texel=[](int q) { return (13*q)>>3; };
    static_assert(texel(stockEnd+512+12*256-8*256)<192*256);
    const int left=service ? 216*256-texel(shutterCenter) : entry ? 148*256-texel(shutterCenter) : upper ? 72*256-texel(shutterCenter) : streetView ? 232*256-texel(shutterCenter) :
                   bank ? 44*256-texel(shutterCenter) : 148*256-texel(shutterCenter);
    // At P08 the two atlas origins differ by 65 texels. Select the
    // origin with the projected landing, even before the boom crosses
    // the lip. Switching it with the camera shifts a repeating joint.
    const int origin=v.z+(entry ? 104*256 : upper ? -8*256 : 64*256);
    const int beyond=v.z+shutter.z-north<eastAt(36) ?
        v.z+(apron>=lidY ? 104*256 : 64*256) : origin;
    for(int y=back ? (v.horizon<0 ? 0 : v.horizon+1) : 0;y<160;++y) {
        const int dy=y-v.horizon;
        const bool roof=dy<0;
        const int height=roof ? planeTop-v.y : v.y-(y<split ? apron : base);
        const int r=__builtin_abs(dy);
        // Q16 units per pixel. Bound only the singularity inside
        // the wall silhouettes, well beyond the longest sight line.
        constexpr int maxStride=512*256;
        const int stride=r ? limit(maxStride,(height*table.inverse(r)+128)>>8) : maxStride;
        const int d=(stride*v.focal)>>8;
        // Use square texels in every direction, including mid-turn.
        const int x=left+texel(v.x+((v.sine*d)>>12));
        const int w=(y<split ? beyond : origin)+((v.cosine*d)>>12);
        const bool far=stride>=32*256;
        const int pitch=texel(stride);
        const int pa=(pitch*v.cosine+524288)>>20;
        const int pc=(524288-pitch*v.sine)>>20;
        auto& a=frame.affine[y];

        // Looking back up the long descents can expose a horizon
        // sample behind the first atlas row. Extend its edge texel.
        // The map moved by 48.75 texels. Six whole tile rows are
        // rotated by the packer. Apply the remaining fraction here.
        const int z=320*256+192+texel(w < -512 ? 0 : 512+w);
        const int u=roof*65536+x-120*pa, t=z-120*pc;
        const int bank=far ? 0 : stride>=23*256 ? 2-roof : 1+roof;
        const unsigned index=unsigned(d+64)>>7;
        const int shade=planeShade.level[index<64 ? index : 64];
        const uint32_t key=16u|(unsigned(bank)<<2)|(unsigned(shade)<<8);
        if (!back) {
            a.bg2Pa=pa;
            a.bg2Pc=pc;
            a.bg2X=u;
            a.bg2Y=t;
            lights.rows[y]=__builtin_bit_cast(LightingLine,key|(InvalidLightingGroup<<16));
            depth.rows[y]={d*256,0};
            continue;
        }
        a.bg3Pa=pa;
        a.bg3Pc=pc;
        a.bg3X=u;
        a.bg3Y=t;
        depth.rows[y].backQ16=d*256;
        const int cut=clamp((back->edge+128)>>8,241);
        back->edge+=back->step;
        auto& window=frame.window[y];
        const unsigned left=cut,right=(cut<<8)|240;
        window.win0H=back->right ? right : left;
        window.win1H=back->right ? left : right;
        window.win0V=160;
        window.winIn=0x3438;
        if (window.win0H==240) lights.rows[y].front.group=InvalidLightingGroup;
        if (window.win1H!=240) lights.rows[y].back=__builtin_bit_cast(LayerLighting,uint16_t(key));
        frame.flags[y]=3;
    }
#ifndef SHOP_LONGPLAY
    lights.rows[160]={{InvalidLightingGroup,0,0,0},{InvalidLightingGroup,0,0,0}};
#endif
    frame.affine[160]={};
    frame.window[160]={};
    frame.flags[160]=0;
}

// Actor sorting and mosaic alignment are complete. Use the hardware
// origin and matrix so the mask follows even a shifted or magnified pose.
// Leave the turn overlay loaded for the following scenery pass.
#if defined(SHOP_LONGPLAY) && defined(SYS_GBA)
__attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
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

#ifndef SHOP_LONGPLAY
// Bank 1 holds four 112 x 64 patches, centered on the three aisles
// and the zinc walkway. Keep a whole line on the base level if it
// crosses a patch boundary during a turn. The other levels share joints.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
#ifdef SYS_GBA
__attribute__((section(".iwram6"),noinline))
#endif
GBA_OPTIMIZE("O2") static void nearFloor(RenderFrame& frame,const LightingFrame& lights,bool back) {
    const auto bottom=renderLayer(frame,159,back);
    const int region=bank==Street ? 3 : bank==Hall ? 1 :
        bottom.Y<(360-48)*256 && bottom.X<128*256 ? 0 : 2;
    constexpr int origin[]={72,16,120,200};
    const int base=origin[region]*256;
    const int left=(288+112*(region&1))*256;
    const int top=(64+64*(region>>1))*256;
    for (int y=159;y>=128;--y) {
        const auto l=back ? lights.rows[y].back : lights.rows[y].front;
        if (l.bank!=1) break;
        auto& a=frame.affine[y];
        auto& x=back ? a.bg3X : a.bg2X;
        auto& z=back ? a.bg3Y : a.bg2Y;
        auto& pa=back ? a.bg3Pa : a.bg2Pa;
        auto& pc=back ? a.bg3Pc : a.bg2Pc;
        const int u=x-base, v=z&(32*256-1);
        if (unsigned(u)>=56*256 || unsigned(u+239*pa)>=56*256 ||
            unsigned(v+239*pc)>=32*256) continue;
        pa*=2;
        pc*=2;
        x=left+2*u;
        z=top+2*v;
    }
}
#endif

#ifdef SYS_GBA
extern "C" {
extern unsigned __cover_start[];
#ifdef SHOP_LONGPLAY
extern const unsigned __load_start_iwram6[], __load_stop_iwram6[];
#endif
#ifndef SHOP_LONGPLAY
extern const unsigned __load_start_iwram5[], __load_stop_iwram5[];
extern const unsigned __load_start_iwram6[], __load_stop_iwram6[], __load_flat_end[];
extern const unsigned __load_start_iwram7[], __load_stop_iwram7[];
#endif
extern const unsigned __load_start_iwram9[], __load_stop_iwram9[];
extern const unsigned __load_start_iwram3[], __load_stop_iwram3[];
extern const unsigned __load_start_iwram4[], __load_stop_iwram4[];
}
#endif
PROJECT_CODE void draw(const View& camera,int subjectDepth,ObjFrame& page,RenderFrame& frame,
                        LightingFrame& lights,MapDepthFrame& depth,uint8_t sellerPose) {
    (void)sellerPose;
    loadTurn();
    ::new (&workspace::storage.scenery) workspace::Scenery;
    View eye=camera;
    eye.doubled=false;
    LandingSplit split{};
    eye.deck=groundAt(eye.x-shutterCenter,eye.z+shutter.z-north);
    {
        // Resume the affine surface beyond the last riser. On the
        // approach the first nose separates the two visible decks.
        const int x=eye.x-shutterCenter,z=eye.z+shutter.z-north;
        Flight f;
        f.prepare(x,z);
        if (stockCutaway(x,z)) eye.deck=lidY;
        const int forward=f.axis>=2 ? -eye.sine : f.axis ? -eye.cosine : eye.cosine;
        const int low=f.axis&1 ? lidY : floorY;
        const int high=low+f.n*treadRise;
        // One fixed ceiling spans each stairwell.
        eye.roof=ceilingY+(f.axis==1 ? 20*treadRise : f.axis==3 ? 15*treadRise :
                         f.axis==2 && x>=p08 ? 0 : f.axis || z>=stairStart ? 5*treadRise : 0);
        eye.split=0;
        eye.apron=eye.deck;
        const int across=-eye.cosine;
        const int gap=f.n*treadRun-96-f.s;
        const int height=eye.y-high;
        // The short landing opens onto the first aisle. Across this
        // opening the CRT deck and the sales floor can share a row.
        if (f.axis==2 && __builtin_abs(across)>=2048 && height>0 &&
            x>=northAt(59) && x<=northAt(50) && z>eastAt(27) && z<eastAt(35)) {
            // Q8 line through the upper nose. Limit the slope only
            // past the point where it traverses the whole screen.
            const int slope=sdiv(gap*32768,height);
            const int step=sdiv((slope<-8388608 ? -8388608 : limit(8388608,slope))*32,across);
            const int origin=120*256-sdiv(forward*eye.focal*256,across);
            split={origin+step*(eye.horizon<0 ? -eye.horizon : 1),step,low,high,across>0};
        } else if (forward==4096 && eye.deck<high && eye.y>high) {
            eye.apron=high;
            const int d=f.n*treadRun-96-f.s;
            eye.split=d<32 ? 160 : eye.horizon+sdiv((eye.y-high)*eye.focal,d);
        } else if ((forward==-4096 || (forward<0 && f.s<f.n*treadRun-96)) && eye.deck>low) {
            // When the boom crosses a riser mid-turn, the paving
            // beyond it still belongs to the lower landing.
            eye.apron=low;
            const int d=f.s-f.n*treadRun+96;
            eye.split=d<32 ? 160 : eye.horizon+sdiv((eye.y-eye.deck)*eye.focal,d);
        }
    }
    const int deck=eye.deck;
    const bool dual=split.high!=0;
    const int first=dual ? (eye.horizon<0 ? 0 : limit(160,eye.horizon+1)) : 160;
    floorWindows(frame,first);
    if (dual) eye.deck=split.low;
    planes(eye,frame,lights,depth,nullptr);
    if (dual) {
        eye.deck=split.high;
        planes(eye,frame,lights,depth,&split);
        eye.deck=deck;
        // VBlank programs row zero before arming the window stream.
        frame.window[0].win0V=160;
        frame.window[0].winIn=0x3438;
    }
#ifdef SYS_GBA
    renderCode::copy(__load_start_iwram6,__load_stop_iwram6,__cover_start);
#endif
#ifndef SHOP_LONGPLAY
    if (!eye.sine || !eye.cosine) {
        nearFloor(frame,lights,false);
        if (dual) nearFloor(frame,lights,true);
    }
#endif
    headerBand.step=0;
    const int inv=fixedRatioQ16(1,eye.focal);
    // Preserve Marquee's paired cover pass. The affine floor stays
    // independent on all 160 rows, including during quarter turns.
    eye.rayEdge=camera.doubled ? 54 : outerRays;
    const int z=eye.z+shutter.z-north;
    // A union of the same open 14-unit proximity intervals used
    // for paired cover. Preserve the exact sub-unit end points.
    struct Bands {
        struct Band { int lo,hi; };
        Band ranges[3][24]{};
        int n[3]{};
        constexpr Bands() {
            for (int j=0;j<3;++j) for (int i=0;i<boxCount;++i) {
                if (!lowPanel(i)) continue;
                const auto& b=panels()[i];
                int lo=b.z0-(j==1 ? 0 : 14*256),hi=b.z1+(j==0 ? 0 : 14*256);
                for (int k=0;k<n[j];) {
                    auto& a=ranges[j][k];
                    if (lo>=a.hi || hi<=a.lo) { ++k; continue; }
                    if (lo>a.lo) lo=a.lo;
                    if (hi<a.hi) hi=a.hi;
                    a=ranges[j][--n[j]];
                }
                ranges[j][n[j]++]={lo,hi};
            }
        }
    };
    static constexpr Bands bands{};
    const int dir=eye.sine ? 2 : eye.cosine<0;
    for (int i=0;i<bands.n[dir];++i) {
        auto b=bands.ranges[dir][i];
        if (z>b.lo && z<b.hi) { eye.rayEdge=60; break; }
    }
    fullPairs=eye.rayEdge==60;
    eye.header=eye.sine || ((((z<eastAt(27) ? p12 : -21*256)-z)^eye.cosine)>=0);
    // A sign wholly above the frame need not be intersected on each
    // ray. Bound the farthest corner by its Manhattan distance, with
    // slack for quantized bearings and the reciprocal table.
    if (z<eastAt(27) && eye.y<floorY+15*256) {
        const int reach=__builtin_abs(z-p12)+__builtin_abs(eye.x-shutterCenter+45*256)+5*256;
        if ((floorY+15*256-eye.y)*eye.focal>(eye.horizon+2)*reach)
            eye.header=false;
    }
    projectBoxes(eye,inv);
#ifdef SYS_GBA
    renderCode::copy(__load_start_iwram3,__load_stop_iwram3,__cover_start);
#endif
#ifndef SHOP_EXPOSURE
    alignas(4) uint8_t sideInk[sizeof(light::sideInk)+sizeof(light::rentalInk)];
    __builtin_memcpy(sideInk,light::sideInk,sizeof(light::sideInk));
    if (!bank)
        __builtin_memcpy(sideInk+sizeof(light::sideInk),light::rentalInk,sizeof(light::rentalInk));
    rasterElbow(eye,subjectDepth,page,inv,sideInk);
#else
    rasterElbow(eye,subjectDepth,page,inv);
#endif
}
#undef PROJECT_CODE
}
#endif
