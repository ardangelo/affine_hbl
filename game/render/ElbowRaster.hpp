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
    // are outside the triangle from this eye to the clear opening.
    const int crossing=wall-eye.x;
    const bool through=origin==0 && eye.sine==4096 && !eye.cosine &&
        eye.x>=counterX && eye.z>=nearJamb && eye.z<farJamb;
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
                           room==1 ? (dz>0 ? north : center-half) :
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
            // Low stock displays along the south and east edges leave
            // space for the camera behind the player's landing. Their
            // equal-height tops meet, so only the first edge is visible.
            if (room==1 && eye.x<eastRail+192 && dx>0) {
                // From the arch both displays end at the wall, with
                // their front edge clipped by the nearer vault rail.
                const int entry=tx(eastRail+192);
                if (entry<depth) {
                    int d=tx(eastCounter);
                    if (dz<0) d=limit(d,tz(south));
                    if (d<entry || (eye.z<south && eye.z+ray.zAt(entry)<south)) d=entry;
                    if (d<depth) {
                        const int bottom=limit(gap,col.projectY(floorY,col.scale(d)));
                        gap=limit(gap,col.projectY(floorY+512,scale));
                        for(int j=gap;j<bottom;++j) col.data()[j]=3;
#ifdef STAGE_CAMERA
                        trace::mark(i,gap,bottom,trace::HighRail,d);
#endif
                    }
                }
            } else if (room==1 && eye.x>=eastRail+192) {
                const int side=eye.z<south ? 0 : dz<0 ? tz(south) : depth;
                const int end=eye.x>eastCounter ? 0 : dx>0 ? tx(eastCounter) : depth;
                int d=limit(side,end);
                int back=depth;
                if (dx<0) back=limit(back,tx(eastRail+192));
                if (eye.z<south && dz>0) back=limit(back,tz(south));
                if (eye.x>eastCounter && dx<0) back=limit(back,tx(eastCounter));

                if (d<back) {
                    const int cut=dx<0 ? roomCut : gap;
                    const int edge=col.counter(d,back,side<end ? eye.x+ray.xAt(d) : eye.z+ray.zAt(d),cut);
                    gap=limit(edge,gap);
#ifdef STAGE_CAMERA
                    trace::mark(i,edge,limit(cut,col.projectY(floorY,col.scale(d))),trace::HighRail,d);
#endif
                }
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
                panel=terminal[clamp((half+u)>>6,96)];
            } else if (!alongX && (zEnd==0 || zEnd==stockEnd)) {
                const int u=zEnd ? coord-shutterCenter : -coord;
                panel=terminal[clamp((half+u)>>6,96)];
            } else {
                const int side=room==1 ? dz<0 : dx>0;
                const int along=room==1 ? coord-wall : room==2 ? coord-north : coord;
                panel=elevation[room==1][side][((along*(room==1 ? 683 : 780))>>16)&63];
            }
#ifdef STAGE_CAMERA
            // A terminal must not switch panels with the ray tangent.
            if ((!room && !alongX && dz>0) || (room==1 && alongX && dx>0)) {
                int faceU=room ? center-coord : coord;
                trace::wrongPanel |= panel!=terminal[clamp((half+faceU)>>6,96)];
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
        // Q8 world units per screen pixel. The clamp affects only
        // hidden rows very close to the horizon. At the maximum stride,
        // the half-span is 75 texels plus at most 32 texels of phase.
        const int stride=r ? limit(40*256,(height*table.inverse[r]+128)>>8) : 40*256;
        const int d=(stride*v.focal)>>8;
        const int u=4*(v.x+((v.sine*d)>>12));
        const int w=4*(v.z+((v.cosine*d)>>12));
        const int pa=(stride*v.cosine+131072)>>18;
        const int pc=(-stride*v.sine+131072)>>18;
        auto& a=frame.affine[y];
        a.bg2Pa=pa;
        a.bg2Pc=pc;
        a.bg2X=(roof ? 368 : 112)*256+(u&8191)-120*pa;
        a.bg2Y=400*256+(w&8191)-120*pc;
        // WIN0 is unused. Its disabled vertical range also makes the
        // inspector restore the page's unrotated BG2 constants on entry.
        frame.window[y]={0,240,0,160,0x3400};
        frame.flags[y]=1;
        lights.rows[y]={{0,uint8_t(1+roof),1,31},{InvalidLightingGroup,0,0,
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
