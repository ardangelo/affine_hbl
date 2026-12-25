#pragma once
// Included by the turn overlay only. The local projection shares the BSP
// gate, rails, room elevations and OBJ stream with the straight renderer.
#include "Elbow.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/shop/Layout.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
namespace turns::elbow {
namespace {
constexpr int floorY=gate.bottom, ceilingY=floorY+10*256;
constexpr int farWall=wall+profile::ends[1]-gate.z;
constexpr int northRail=shop::firstRail, eastRail=wall+shop::secondExit-gate.z-192;
constexpr auto& jamb=level::renderSurfaces[level::linedefs[gate.linedef].sidedefOffset];
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail && farJamb<endWall);

// The opening's transparent rectangle is the compiled portal. Keep the
// transposed jamb columns and one repeating patch of the actual floor.
EWRAM_BSS uint8_t arch[96][64], terminal[96][64], rail[32][8], floorTile[32*32], roofTile[32*32];
struct Sight { uint8_t top,bottom; bool gallery; };
EWRAM_BSS Sight sight[90];
struct Tables {
    int inverse[513]{};
    uint16_t scale[1537]{};
    constexpr Tables() {
        for (int i=1;i<=512;++i) inverse[i]=(65536+i/2)/i;
        for (int i=4;i<=1536;++i) scale[i]=(131072+i/2)/i;
    }
};
constexpr Tables table{};
constexpr int limit(int a,int b) { return a<b ? a : b; }
inline int bound(int x) { return x<0 ? 0 : limit(x,60); }
inline int rayLength(int delta,int ray) {
    return ray ? (delta*table.inverse[__builtin_abs(ray)]+128)>>8 : 65535;
}
struct Ray {
    int dx,dz,tx;
    int xAt(int d) const { return (dx*d)>>8; }
    int zAt(int d) const { return (dz*d)>>8; }
};
struct SurfaceHit {
    int d;
    const uint8_t* tex;
    int shift;
};
struct Column {
    const View& eye;
    const int* distance;
    alignas(4) uint8_t samples[72];
    uint8_t* pixels=samples+4;
    // Scale is pixels per Q8 distance in Q12, before OBJ expansion.
    int projectY(int y,int scale) const {
        return bound((eye.horizon+(((eye.y-y)*scale+2048)>>12))>>1);
    }
    int scale(int d) const { return (eye.focal*table.scale[d<32 ? 4 : limit(1536,(d+4)>>3)])>>8; }
    __attribute__((always_inline)) void face(SurfaceHit hit, int lo, int hi) {
        // 64 vertical texels over 10 units, addressed top-down.
        const int step=(hit.d*recip)>>8;
        int t=(ceilingY-eye.y)*102+(2*lo+1-eye.horizon)*step;
        const int inc=2*step;
        for (int j=lo;j<hi;++j,t+=inc) {
            int k=(unsigned(t)>>12)&63;
            pixels[j]=(hit.tex[k]>>hit.shift)&15;
        }
    }
    int recip;
    __attribute__((always_inline)) void flat(const Ray& ray,int start,int stop,const uint8_t* tile) {
        const int x=eye.x, z=eye.z;
        for (int j=start;j<stop;++j) {
            const int d=distance[j];
            const int u=(x+ray.xAt(d))>>6, v=(z+ray.zAt(d))>>6;
            pixels[j]=tile[((v&31)<<5)+(u&31)];
        }
    }
    __attribute__((always_inline)) int counter(const Ray& ray,int d,int back,int u) {
        const int frontScale=scale(d);
        const int top=projectY(floorY+512,frontScale);
        const int bottom=projectY(floorY,frontScale);
        int a=projectY(floorY+512,scale(back));
        // Reuse the indexed counter face, with its turquoise top edge.
        const uint8_t* texture=rail[(u>>6)&31];
        for (int i=a;i<top;++i) pixels[i]=3;
        int t=0, step=(d*recip*5)>>10;
        for (int i=top;i<bottom;++i,t+=step) pixels[i]=texture[limit(t>>12,7)];
        flat(ray,bottom,60,floorTile);
        return a;
    }
};

GBA_OPTIMIZE("O3", "no-tree-loop-distribute-patterns") TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,uint32_t* out) {
    // The pitch approximation is the same shifted horizon used by KL2.
    // Compute planar floor distances once, shared across all columns.
    int distance[60];
    const int inv=fixedRatioQ16(1,eye.focal);
    const int r=(inv*102+128)>>8;
    for (int j=0;j<60;++j) {
        const int y=2*j+1-eye.horizon;
        const int dy=y<0 ? ceilingY-eye.y : eye.y-floorY;
        const int a=__builtin_abs(y);
        distance[j]=a<5 ? 65535 : (dy*eye.focal*(table.inverse[a]>>4))>>12;
    }
    Column col{eye,distance,{},nullptr,r};
    col.pixels=col.samples+4;
    const bool gallery=eye.x>=wall;
    for (int i=0;i<90;++i) {
        const int q=((2*i-89)*inv)>>8;
        const int dx=(eye.sine*256+eye.cosine*q)>>12;
        const int dz=(eye.cosine*256-eye.sine*q)>>12;
        const auto tx=[&](int x){return rayLength(__builtin_abs(x-eye.x),dx);};
        const auto tz=[&](int z){return rayLength(__builtin_abs(z-eye.z),dz);};
        Ray ray{dx,dz,tx(wall)};
        int open=-1, u=0;
        bool room=gallery;
        // Intersect the shared partition first. Only rays inside its XZ
        // aperture continue into the perpendicular room. The lintel is
        // projected at this near depth even when the far room is visible.
        if (gallery ? dx<0 : dx>0) {
            const int z=eye.z+ray.zAt(ray.tx);
            if (z>=(gallery ? center-half : 0) && z<(gallery ? center+half : endWall)) {
                u=(center+half-z)>>6;
                if (gallery) u=95-u;
                open=ray.tx;
                if (z>=nearJamb && z<farJamb) room=!room;
            }
        }
        const int endX=room ? farWall : -half;
        const int endZ=room ? center+(dz>0 ? half : -half) : dz>0 ? endWall : 0;
        const int dX=tx(endX), dZ=tz(endZ);
        const bool solid=open>=0 && gallery==room;
        const bool alongX=dX<dZ && (room ? dx>0 : dx<0);
        const int depth=solid ? open : alongX ? dX : dZ;
        const int side=room ? dz<0 : !alongX;
        const int coord=alongX ? eye.z+ray.zAt(depth) : eye.x+ray.xAt(depth);
        const int along=room ? coord-wall : coord;
        const auto* src=textures::elevation(room,side)+(((along*(room ? 683 : 780))>>16)&63)*64;
        int gap=60;
        // Occlude the distant floor at the two authored cover rails.
        if (room && dx>0 && eye.x<eastRail) {
            const int d=tx(eastRail);
            if (d<depth) gap=col.counter(ray,d,tx(eastRail+192),eye.z+ray.zAt(d));
        }
        if (dz && ((dz>0 && eye.z<northRail) || (dz<0 && eye.z>northRail+192))) {
            const int d=tz(northRail+(dz<0 ? 192 : 0));
            if (d<depth && (gallery || open<0 || d<open) && eye.x+ray.xAt(d)<wall)
                gap=col.counter(ray,d,tz(northRail+(dz>0 ? 192 : 0)),eye.x+ray.xAt(d));
        }
        const int scale=col.scale(depth);
        const int top=col.projectY(ceilingY,scale), bottom=col.projectY(floorY,scale);
        int start=0;
        if (open>=0) {
            const int front=solid ? scale : col.scale(open);
            const int lintel=col.projectY(ceilingY,front);
            start=solid ? bottom : col.projectY(gate.top,front);
            col.face({open,arch[clamp(u,96)],0},lintel,limit(gap,start));
            col.flat(ray,0,lintel,roofTile);
        } else {
            col.flat(ray,0,top,roofTile);
        }
        sight[i]={uint8_t(open<0 || solid ? 0 : start),uint8_t(gap),room};
        if (!solid) {
            if (start<top) {
                if (open>=0) col.flat(ray,start,top,roofTile);
                start=top;
            }
            const bool cap=(room && alongX) || (!room && !alongX && dz<0);
            const auto* panel=cap ? terminal[clamp((half+(room ? center : 0)-coord)>>6,96)] : src;
            col.face({depth,panel,cap ? 0 : int(textures::shift(room,side))},start,limit(bottom,gap));
        }
        col.flat(ray,bottom,gap,floorTile);
        const int x=i+4+8*((i*171)>>12);
        const int offset=(x>>5)*128+((x>>3)&3)*32+(x&7);
        for (int row=0;row<3;++row) {
            for (int k=0;k<4;++k) {
                unsigned a,b;
                const uint8_t* src=col.samples+row*24+k*8;
                __builtin_memcpy(&a,src,4);
                __builtin_memcpy(&b,src+4,4);
                a=(a|(a>>4))&0x00ff00ff;
                b=(b|(b>>4))&0x00ff00ff;
                out[offset+row*512+k*8]=((a|(a>>8))&65535)|((b|(b>>8))<<16);
            }
        }
    }
}
}

// Clip the actor against the projected jamb and the counter at its feet.
// X bounds follow the actual rays. Sample the vertical limits at the pivot.
TURN_CODE SpritePlan::Cut opening(int x,bool gallery) {
    int i=clamp((x*3)>>3,90);
    int lo=i, hi=i;
    if (sight[i].gallery!=gallery) return {};
    while (lo>0 && sight[lo-1].gallery==gallery) --lo;
    while (hi<90 && sight[hi].gallery==gallery) ++hi;
    auto screen=[](int n){ return uint8_t(((n*8+1)*21846)>>16); };
    return {screen(lo),screen(hi),screen(sight[i].top),screen(sight[i].bottom)};
}

GBA_COLD_CODE void prepare() {
    const auto* tiles=cellData();

    auto texel=[&](int u,int v) {
        int i=tiles[(v/8)*generated::assets::affineMapSize+u/8];
        const int block=v>=256 ? 3 : v>>6;
        int n=blockPixels(block)[i*64+(v&7)*8+(u&7)]&15;
        return n ? n : 1;
    };
    for (int u=0;u<96;++u)
        for (int v=0;v<64;++v) {
            arch[u][v]=texel(jamb.materialU0+u,jamb.materialV0+63-v);
            terminal[u][v]=texel(level::renderSurfaces[profile::surface].materialU0+u,63-v);
        }
    constexpr auto& floor=level::renderSurfaces[level::linedefs[play::findNamed(level::runtime.linedefs,"Gallery-bed0")].sidedefOffset];
    constexpr auto& ceiling=level::renderSurfaces[level::linedefs[play::findNamed(level::runtime.linedefs,"Gallery-lid")].sidedefOffset];
    constexpr auto& counter=level::renderSurfaces[level::linedefs[play::findNamed(level::runtime.linedefs,"Gallery-front")].sidedefOffset];
    for (int u=0;u<32;++u)
        for (int v=0;v<8;++v) rail[u][v]=texel(counter.materialU0+u,counter.materialV1-1-v);
    for (int t=0;t<1024;++t) {
        floorTile[t]=texel(floor.materialU0+48-(t>>5),floor.materialV0+(t&31));
        roofTile[t]=texel(ceiling.materialU0+32-(t>>5),ceiling.materialV0+(t&31));
    }
}

GBA_COLD_CODE void draw(const View& eye,ObjFrame& page) {
    loadTurn();
    // 24x24 samples inside each doubled 32x32 OBJ. The unused border
    // stays outside the 64-pixel hardware box on both display pages.
    page.oam[1].affine=page.oam[2].affine=96;
    auto reduced=eye;
    reduced.focal=(eye.focal*3+2)>>2;
    reduced.horizon=(eye.horizon*3+2)>>2;
    rasterElbow(reduced,page.words);
}
}
#endif
