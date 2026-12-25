#pragma once
// Included by the turn overlay only. The local projection shares the BSP
// gates, rails, room elevations and OBJ stream with the inspection view.
#include "Elbow.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/shop/Layout.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
namespace turns::elbow {
namespace {
constexpr int floorY=gate.bottom, ceilingY=floorY+10*256;
constexpr int northRail=shop::firstRail, eastRail=wall+shop::secondExit-gate.z-192;
constexpr auto& jamb=level::renderSurfaces[level::linedefs[gate.linedef].sidedefOffset];
constexpr auto& surround=level::renderSurfaces[level::linedefs[shutter.linedef].sidedefOffset];
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail+192 && farJamb<endWall);

// Both openings use the compiled portal rectangles. Unpack their panels
// into columns once so the inner stripe loop reads sequential bytes.
EWRAM_BSS uint8_t arch[96][64], door[96][64], terminal[96][64], rail[32][16], elevation[2][2][64][64];
EWRAM_BSS uint8_t farTerminal[96][64], farElevation[2][2][64][64];

// A far wall texel covers several source rows. Pre-filter the indexed
// columns once, retaining all 64 addresses and the same texture phase.
struct WallFilter {
    uint8_t index[16][16][16]{};
    constexpr WallFilter() {
        int rgb[16][3]{};
        for(int i=1;i<16;++i) for(int j=0;j<3;++j)
            rgb[i][j]=(generated::assets::palette[i]>>(j*5))&31;
        // Only evaluate each unordered triplet once, also keeping
        // compile-time evaluation within the Wasm compiler's limit.
        for (int a=1;a<16;++a) for (int b=a;b<16;++b) for (int c=b;c<16;++c) {
            const int r=rgb[a][0]+rgb[b][0]+rgb[c][0];
            const int g=rgb[a][1]+rgb[b][1]+rgb[c][1];
            const int blue=rgb[a][2]+rgb[b][2]+rgb[c][2];
            int best=30000, match=1;
            for (int k=1;k<16;++k) {
                const int x=r-3*rgb[k][0], y=g-3*rgb[k][1], z=blue-3*rgb[k][2];
                const int score=x*x+y*y+z*z;
                if (score<best) {
                    match=k;
                    best=score;
                }
            }
            index[a][b][c]=index[a][c][b]=index[b][a][c]=match;
            index[b][c][a]=index[c][a][b]=index[c][b][a]=match;
        }
    }
    void filter(uint8_t* dst,const uint8_t* src) const {
        for (int i=0;i<64;++i)
            dst[i]=index[src[i ? i-1 : 0]][src[i]][src[i<63 ? i+1 : 63]];
    }
};
constexpr WallFilter wallFilter{};
struct Sight { uint8_t top,bottom; uint8_t rooms, lookout; };
EWRAM_BSS Sight sight[120];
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
inline int bound(int x) { return x<0 ? 0 : limit(x,80); }
inline int rayLength(int delta,int ray) {
    return ray ? (delta*table.inverse[__builtin_abs(ray)]+128)>>8 : 65535;
}
struct Ray {
    int dx,dz;
    int xAt(int d) const { return (dx*d)>>8; }
    int zAt(int d) const { return (dz*d)>>8; }
};
// The high six bits select the row. Incrementing an unsigned Q26
// coordinate wraps at 64 without a second mask in the inner loop.
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count) {
#ifdef SYS_GBA
    // Enter the unrolled group at its remainder. All samples, even a
    // single lintel texel, use the same Q26 lookup as the host loop.
    asm volatile(
        "rsb ip,%[count],#0\n"
        "and ip,ip,#7\n"
        "add ip,ip,ip,lsl #1\n"
        "add pc,pc,ip,lsl #2\n"
        "nop\n"
        "1:\n"
        ".rept 8\n"
        "ldrb ip,[%[src],%[v],lsr #26]\n"
        "add %[v],%[v],%[dv]\n"
        "strb ip,[%[dst]],#1\n"
        ".endr\n"
        "subs %[count],%[count],#8\n"
        "bgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [count] "+&r"(count)
        : [src] "r"(src), [dv] "r"(dv) : "ip","cc","memory");
#else
    while (count>=8) {
#pragma GCC unroll 8
        for (int j=0;j<8;++j,v+=dv) dst[j]=src[v>>26];
        dst+=8;
        count-=8;
    }
    for (int j=0;j<count;++j,v+=dv) dst[j]=src[v>>26];
#endif
}
struct Column {
    const View& eye;
    int recip;
    uint32_t samples[20];
    uint8_t* data() { return reinterpret_cast<uint8_t*>(samples); }
    // Scale is pixels per Q8 distance in Q12, before OBJ expansion.
    int projectY(int y,int scale) const {
        return bound((eye.horizon+(((eye.y-y)*scale+2048)>>12))>>1);
    }
    int scale(int d) const { return (eye.focal*table.scale[d<32 ? 4 : limit(1536,(d+4)>>3)])>>8; }
    void face(const uint8_t* tex,int d,int lo,int hi) {
        if (lo>=hi) return;
        const int step=(d*recip)>>8;
        const int t=(ceilingY-eye.y)*102+(2*lo+1-eye.horizon)*step;
        stripe(data()+lo,tex,unsigned(t)<<14,unsigned(step)<<15,hi-lo);
    }
    __attribute__((always_inline)) int counter(int d,int back,int u,int cut) {
        const int frontScale=scale(d);
        const int top=limit(cut,projectY(floorY+512,frontScale));
        const int bottom=limit(cut,projectY(floorY,frontScale));
        int a=limit(cut,projectY(floorY+512,scale(back)));
        // Reuse the indexed counter face, with its turquoise top edge.
        const uint8_t* texture=rail[(u>>6)&31];
        for (int i=a;i<top;++i) data()[i]=3;
        const unsigned step=(d*recip*5)>>10;
        if (top<bottom) stripe(data()+top,texture,0,step<<14,bottom-top);

        return a;
    }
};

TURN_CODE __attribute__((noinline)) int displays(Column& col,Ray ray,int depth,
                                                 int roomCut,int gap,[[maybe_unused]] int i) {
    const auto& eye=col.eye;
    const auto dx=ray.dx,dz=ray.dz;
    const auto tx=[&](int x){return rayLength(__builtin_abs(x-eye.x),dx);};
    const auto tz=[&](int z){return rayLength(__builtin_abs(z-eye.z),dz);};
    // The boom can pass above one display while looking
    // across the aisle at the other. Draw both intervals.
    const int edge=eastRail+192;
    const int begin=eye.x>=edge ? 0 : dx>0 ? tx(edge) : depth;
    const int end=dx<0 ? limit(depth,tx(edge)) : depth;
    if (begin<end) {
        int cut=dx<0 ? roomCut : gap;
        auto display=[&](int a,int b,int u) {
            if (a>=b) return;
            const int line=col.counter(a,b,u,cut);
#ifdef STAGE_CAMERA
            trace::mark(i,line,limit(cut,col.projectY(floorY,col.scale(a))),trace::HighRail,a);
#endif
            gap=limit(line,gap);
            cut=line;
        };
        if (eye.z<south || eye.x>eastCounter) {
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

GBA_OPTIMIZE("O3", "no-tree-loop-distribute-patterns") TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,uint32_t* out) {
#ifdef STAGE_CAMERA
    trace::eye=eye;
    trace::subject={};
    trace::wrongPanel=false;
#endif
    const int inv=fixedRatioQ16(1,eye.focal);
    Column col{eye,(inv*102+128)>>8,{}};
    const int origin=eye.x<wall ? 0 : eye.z<north ? 1 : 2;
    // Looking down the Gallery, rays inside the arch need no Arcade
    // traversal. Draw any visible lintel directly. The Arcade counters
    // are outside this triangle or below the bottom scanline. When
    // looking east the far edge of the west return has constant depth.
    const int crossing=wall-eye.x;
    const bool through=origin==0 && eye.sine==4096 && !eye.cosine &&
        eye.z>=nearJamb && eye.z<farJamb &&
        (eye.x>=counterX || col.projectY(floorY+512,col.scale(counterX-eye.x))==80);
    const int lintel=through ? col.projectY(gate.top,col.scale(crossing)) : 0;
    for (int i=0;i<120;++i) {
        const int q=((2*i-119)*inv)>>8;
        const int dx=(eye.sine*256+eye.cosine*q)>>12;
        const int dz=(eye.cosine*256-eye.sine*q)>>12;
        const Ray ray{dx,dz};
        const auto tx=[&](int x){return rayLength(__builtin_abs(x-eye.x),dx);};
        const auto tz=[&](int z){return rayLength(__builtin_abs(z-eye.z),dz);};
#pragma GCC unroll 20
        for (int j=0;j<20;++j) col.samples[j]=0;
#ifdef STAGE_CAMERA
        trace::mark(i,0,80,trace::Plane,0);
#endif
        int room=origin, start=0, gap=80;
        int lookout=80, guards=80;
        unsigned seen=0;
        if (through && unsigned(eye.z+ray.zAt(crossing)-nearJamb)<unsigned(farJamb-nearJamb)) {
            if (lintel) {
                const int u=clamp((center+half-eye.z-ray.zAt(crossing))>>6,96);
                col.face(arch[u],crossing,0,lintel);
#ifdef STAGE_CAMERA
                trace::mark(i,0,lintel,trace::Arch,crossing);
#endif
                start=lintel;
            }
            room=1;
            seen=1;
        }
        // Walk strictly forward through the two possible partitions.
        // The same face and texture coordinate are used from either side.
        for (;;) {
            seen|=1u<<room;
            const int xEnd=room==0 ? (dx>0 ? wall : -half) :
                           room==1 ? (dx>0 ? east : wall) :
                           shutterCenter+(dx>0 ? half : -half);
            const int zEnd=room==0 ? (dz>0 ? endWall : 0) :
                           room==1 ? (dz>0 ? north : southWall) :
                           (dz>0 ? stockEnd : north);
            const int xd=tx(xEnd), zd=tz(zEnd);
            const bool alongX=xd<zd;
            const int depth=alongX ? xd : zd;
            const int coord=alongX ? eye.z+ray.zAt(depth) : eye.x+ray.xAt(depth);
            const int scale=col.scale(depth);
            const int top=col.projectY(ceilingY,scale);
            const int bottom=col.projectY(floorY,scale);
            const int first=top>start ? top : start;
            // Only the part above the previous counter remains visible.
            // Clip the tread at the room boundary as well.
            const int roomCut=gap;
            if (room!=2) {
                const int rail=room ? eastRail : northRail;
                const int sign=room ? dx : dz;
                const int from=room ? eye.x : eye.z;
                if (sign>0 ? from<rail : from>rail+192) {
                    const int front=rail+(sign<0 ? 192 : 0);
                    const int back=rail+(sign>0 ? 192 : 0);
                    const int d=room ? tx(front) : tz(front);
                    if (d<depth) {
                        const int cut=gap;
                        gap=col.counter(d,limit(depth,room ? tx(back) : tz(back)),
                                        room ? eye.z+ray.zAt(d) : eye.x+ray.xAt(d),cut);
#ifdef STAGE_CAMERA
                        trace::mark(i,gap,limit(cut,col.projectY(floorY,col.scale(d))),
                                    trace::LowRail+room,d);
#endif
                    }
                }
            }
            // The Gallery guards stand between the rail and the end
            // displays. Distant countertops cannot mask their feet.
            if (room==1) guards=gap;
            // Both low displays run from the back of the vault rail
            // to the outer wall. West of the rail there is only one
            // interval, clipped by the vault in front of it.
            if (room==1 && eye.x<eastRail+192 && eye.z>=south && dx>0) {
                const int entry=tx(eastRail+192);
                if (entry<depth) {
                    const int eastD=tx(eastCounter);
                    int d=dz<0 ? limit(eastD,tz(south)) : eastD;
                    if (d<entry) d=entry;
                    if (d<depth) {
                        const int u=d==eastD ? eye.z+ray.zAt(d) : eye.x+ray.xAt(d);
                        const int cut=gap;
                        gap=col.counter(d,depth,u,cut);
#ifdef STAGE_CAMERA
                        trace::mark(i,gap,limit(cut,col.projectY(floorY,col.scale(d))),trace::HighRail,d);
#endif
                    }
                }
            } else if (room==1) {
                gap=displays(col,ray,depth,roomCut,gap,i);
            }
            // The lookout stands in front of the west return. Only
            // nearer counters can mask his billboard.
            if (!room && dz>0) lookout=gap;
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
                    trace::mark(i,edge,limit(cut,col.projectY(floorY,col.scale(d))),trace::LowRail,d);
#endif
                }
            }
            // 6.4 source texels per world unit, sampled every two
            // screen rows. Filter when the footprint exceeds 1.6.
            const bool distant=depth>eye.focal*32;
            const auto& shelves=distant ? farTerminal : terminal;
            const uint8_t* panel;
            int next=-1;
            if (alongX && xEnd==wall) {
                const int u=clamp((center+half-coord)>>6,96);
                panel=arch[u];
                if (coord>=nearJamb && coord<farJamb) next=1-room;
            } else if (!alongX && zEnd==north && coord>=shutterCenter-half) {
                const int u=clamp((coord-shutterCenter+half)>>6,96);
                panel=door[u];
                if (coord>=shutterCenter+shutter.left && coord<shutterCenter+shutter.right)
                    next=3-room;
            } else if ((!room && !alongX && zEnd==endWall) ||
                       (room==1 && alongX && xEnd==east)) {
                // End caps have a fixed normal. A strafe must never select
                // a different elevation on the far side of the centre ray.
                const int u=room ? center-coord : coord;
                panel=shelves[clamp((half+u)>>6,96)];
            } else if (!alongX && (zEnd==0 || zEnd==stockEnd)) {
                const int u=zEnd ? coord-shutterCenter : -coord;
                panel=shelves[clamp((half+u)>>6,96)];
            } else {
                const int side=room==1 ? dz<0 : dx>0;
                const int along=room==1 ? coord-wall : room==2 ? coord-north : coord;
                panel=(distant ? farElevation : elevation)[room==1][side][((along*(room==1 ? 683 : 780))>>16)&63];
            }
#ifdef STAGE_CAMERA
            // A terminal must not switch panels with the ray tangent.
            if ((!room && !alongX && dz>0) || (room==1 && alongX && dx>0)) {
                int faceU=room ? center-coord : coord;
                trace::wrongPanel |= panel!=shelves[clamp((half+faceU)>>6,96)];
            }
            const int surface=alongX && xEnd==wall ? int(trace::Arch) :
                              !alongX && zEnd==north ? int(trace::Door) : trace::ArcadeWall+room;
            trace::mark(i,first,limit(next<0 ? bottom : col.projectY(gate.top,scale),gap),
                        surface,depth);
#endif
            if (next<0) {
                col.face(panel,depth,first,limit(bottom,gap));
                break;
            }
            const int lintel=col.projectY(gate.top,scale);
            col.face(panel,depth,first,limit(lintel,gap));
            start=lintel;
            room=next;
        }
        sight[i]={uint8_t(start),uint8_t(guards),uint8_t(seen),uint8_t(dz>0 ? lookout : gap)};
        const int offset=(i>>5)*128+((i>>3)&3)*32+(i&7);
#pragma GCC unroll 10
        for (int j=0;j<10;++j) {
            auto a=col.samples[j*2], b=col.samples[j*2+1];
            a=(a|(a>>4))&0x00ff00ff;
            b=(b|(b>>4))&0x00ff00ff;
            out[offset+(j>>2)*512+(j&3)*8]=((a|(a>>8))&65535)|((b|(b>>8))<<16);
#ifdef SYS_GBA
            // Keep the compiler from scheduling all twenty loads ahead
            // of the stores and spilling half the column to the stack.
            asm volatile("" ::: "memory");
#endif
        }
    }
}
}

// Clip the actor against the projected jamb and the counter at its feet.
// X bounds follow the actual rays. Sample the vertical limits at the pivot.
TURN_CODE SpritePlan::Cut opening(int x,bool gallery) {
    int i=clamp(x>>1,120);
    int lo=i, hi=i;
    const int mask=gallery ? 2 : 1;
    if (!(sight[i].rooms&mask)) return {};
    while (lo>0 && (sight[lo-1].rooms&mask)) --lo;
    while (hi<120 && (sight[hi].rooms&mask)) ++hi;
    auto screen=[](int n){ return uint8_t(n*2); };
    return {screen(lo),screen(hi),screen(sight[i].top),screen(gallery ? sight[i].bottom : sight[i].lookout)};
}

GBA_COLD_CODE void prepare() {
    for (int room=0;room<2;++room)
        for (int side=0;side<2;++side)
            for (int i=0;i<4096;++i)
                elevation[room][side][i/64][i%64]=(textures::elevation(room,side)[i]>>textures::shift(room,side))&15;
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
            door[u][v]=texel(surround.materialU0+u,surround.materialV0+63-v);
            terminal[u][v]=texel(level::renderSurfaces[profile::surface].materialU0+u,63-v);
        }
    for (int u=0;u<96;++u) wallFilter.filter(farTerminal[u],terminal[u]);
    for (int room=0;room<2;++room)
        for (int side=0;side<2;++side)
            for (int u=0;u<64;++u)
                wallFilter.filter(farElevation[room][side][u],elevation[room][side][u]);
    constexpr auto& counter=level::renderSurfaces[level::linedefs[play::findNamed(level::runtime.linedefs,"Gallery-front")].sidedefOffset];
    for (int u=0;u<32;++u)
        for (int v=0;v<16;++v) rail[u][v]=texel(counter.materialU0+u,counter.materialV1-1-limit(v,7));
}

// Transparent wall samples reveal a full-resolution affine floor or
// ceiling. Transform each scanline once, using the same rays as the OBJ
// pass. Rebase by a whole texture period to stay inside the atlas.
TURN_CODE __attribute__((noinline)) void planes(const View& v,RenderFrame& frame,
                                              LightingFrame& lights,MapDepthFrame& depth) {
    for(int y=0;y<160;++y) {
        const int dy=y-v.horizon;
        const bool roof=dy<0;
        const int height=roof ? ceilingY-v.y : v.y-floorY;
        const int r=__builtin_abs(dy);
        // Q16 units per pixel. Bound only the singularity inside
        // the wall silhouettes, well beyond the longest sight line.
        constexpr int maxStride=192*256;
        const int stride=r ? limit(maxStride,(height*table.inverse[r]+128)>>8) : maxStride;
        const int d=(stride*v.focal)>>8;
        const int u=4*(v.x+((v.sine*d)>>12));
        const int w=4*(v.z+((v.cosine*d)>>12));
        // Switch to the half-size patch before a row can outrun
        // the repeat pad. Keep true depth for sprites and diagnostics.
        const bool far=stride>=32*256;
        const int pitch=far ? stride>>1 : stride;
        const int pa=(pitch*v.cosine+131072)>>18;
        const int pc=(-pitch*v.sine+131072)>>18;
        auto& a=frame.affine[y];
        a.bg2Pa=pa;
        a.bg2Pc=pc;
        const int x=far ? 96*256+(u>>1) : 96*256+(u&8191);
        const int z=far ? 368*256+(w>>1) : 384*256+(w&8191);
        a.bg2X=roof*65536+x-120*pa;
        a.bg2Y=z-120*pc;
        const int bank=far ? 0 : stride>=23*256 ? 2-roof : 1+roof;
        // WIN0 is unused. Its disabled vertical range also makes the
        // inspector restore the page's unrotated BG2 constants on entry.
        frame.window[y]={0,240,0,160,0x3400};
        frame.flags[y]=1;
        lights.rows[y]={{0,uint8_t(bank),1,31},{InvalidLightingGroup,0,0,
                      uint8_t(v.doubled ? FrontMosaic : 0)}};
        depth.rows[y]={d*256,0};
        if (v.doubled) {
            frame.affine[y+1]=a;
            frame.window[y+1]=frame.window[y];
            frame.flags[y+1]=1;
            lights.rows[y+1]=lights.rows[y];
            depth.rows[y+1]=depth.rows[y];
            ++y;
        }
    }
    frame.affine[160]={};
    frame.window[160]={};
    frame.flags[160]=0;
}

GBA_COLD_CODE void draw(const View& eye,ObjFrame& page,RenderFrame& frame,
                        LightingFrame& lights,MapDepthFrame& depth) {
    loadTurn();
    planes(eye,frame,lights,depth);
    rasterElbow(eye,page.words);
}
}
#endif
