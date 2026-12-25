#pragma once
// Included by the turn overlay only. The local projection shares the BSP
// gates, rails, room elevations and OBJ stream with the inspection view.
#include "Elbow.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/shop/Layout.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "register.hpp"
#include "system/RunnerTiles.hpp"
namespace turns::elbow {
EWRAM_BSS Span runner[120];
namespace {
constexpr int floorY=gate.bottom, ceilingY=floorY+10*256;
constexpr int northRail=shop::firstRail, eastRail=recess-192;
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail+192 && farJamb<endWall);

// Compare logical column addresses in the editor even when two panels
// share their texels. Only resolve a byte offset when drawing a stripe.
using namespace generated::assets::walls;
static_assert(sizeof(elevation) == 4*64*sizeof(uint16_t));
static_assert(sizeof(farElevation) == sizeof(elevation));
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
// Unsigned Q32 phase wraps at the end of a whole column. Keep the
// row shift immediate in both the six- and seven-bit sampling kernels.
template<int Shift, int Nibble=-1>
__attribute__((always_inline)) inline void sampleRows(uint8_t* dst, const uint8_t* src,
                                                     unsigned v,unsigned dv,int count) {
#ifdef SYS_GBA
    // Enter the unrolled group at its remainder. All samples, even a
    // single lintel texel, use the same phase lookup as the host loop.
    asm volatile(
        "rsb ip,%[count],#0\n"
        "and ip,ip,#7\n"
        ".if %c[nibble] < 0\n"
        "add ip,ip,ip,lsl #1\n"
        "add pc,pc,ip,lsl #2\n"
        ".else\n"
        "add pc,pc,ip,lsl #4\n"
        ".endif\n"
        "nop\n"
        "1:\n"
        ".rept 8\n"
        "ldrb ip,[%[src],%[v],lsr #%c[shift]]\n"
        ".if %c[nibble] == 0\n"
        "and ip,ip,#15\n"
        ".elseif %c[nibble] == 1\n"
        "mov ip,ip,lsr #4\n"
        ".endif\n"
        "add %[v],%[v],%[dv]\n"
        "strb ip,[%[dst]],#1\n"
        ".endr\n"
        "subs %[count],%[count],#8\n"
        "bgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [count] "+&r"(count)
        : [src] "r"(src), [dv] "r"(dv), [shift] "i"(Shift), [nibble] "i"(Nibble) : "ip","cc","memory");
#else
    const auto sample=[&](unsigned phase) {
        const unsigned pair=src[phase>>Shift];
        if constexpr (Nibble==1) return pair>>4;
        if constexpr (Nibble==0) return pair&15;
        return pair;
    };
    while (count>=8) {
#pragma GCC unroll 8
        for (int j=0;j<8;++j,v+=dv) dst[j]=sample(v);
        dst+=8;
        count-=8;
    }
    for (int j=0;j<count;++j,v+=dv) dst[j]=sample(v);
#endif
}
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count) {
    sampleRows<26>(dst,src,v,dv,count);
}
// Select both the row shift and nibble once per visible span. A packed
// sample needs one extra ARM instruction, so its unrolled stride is 16 bytes.
TURN_CODE __attribute__((noinline)) void fineStripe(uint8_t* dst, unsigned offset,
                                                   unsigned v,unsigned dv,int count) {
    const auto* src=(offset&4 ? textures::pixels() : textures::column(0))+(offset&~7u);
    if (offset&1) {
        if (offset&2) sampleRows<25,1>(dst,src,v,dv,count);
        else sampleRows<25,0>(dst,src,v,dv,count);
    } else {
        if (offset&2) sampleRows<26,1>(dst,src,v,dv,count);
        else sampleRows<26,0>(dst,src,v,dv,count);
    }
}
static_assert(sizeof(arch)==480*sizeof(uint16_t) && sizeof(door)==sizeof(arch) &&
              sizeof(terminal)==sizeof(arch) && sizeof(arcade)==sizeof(arch) &&
              sizeof(gallery)==sizeof(arch) && sizeof(railDetail)==128*sizeof(uint16_t));
inline int panelIndex(int u,int d,int focal,bool stock=false) {
    // The second part of each table holds a 96x64 area-filtered mip.
    // Use the filtered level below four wall samples per world unit
    // (3.2 for the Stockroom end wall).
    const int x=clamp(u>>4,384);
    return d>focal*(stock ? 40 : 32) ? 384+(x>>2) : x;
}
struct Column {
    const View& eye;
    int recip;
    uint32_t samples[20];
    int subjectDepth, subjectEdge, visible;
    uint8_t* data() { return reinterpret_cast<uint8_t*>(samples); }
    // Scale is pixels per Q8 distance in Q12, before OBJ expansion.
    int projectY(int y,int scale) const {
        return bound((eye.horizon+(((eye.y-y)*scale+2048)>>12))>>1);
    }
    int scale(int d) const { return (eye.focal*table.scale[d<32 ? 4 : limit(1536,(d+4)>>3)])>>8; }
    void face(unsigned offset,int d,int lo,int hi) {
        if (lo>=hi) return;
        const int step=(d*recip)>>8;
        const int t=(ceilingY-eye.y)*102+(2*lo+1-eye.horizon)*step;
        fineStripe(data()+lo,offset,unsigned(t)<<14,unsigned(step)<<15,hi-lo);
    }
    __attribute__((always_inline)) int counter(int d,int back,int u,int cut) {
        const int frontScale=scale(d);
        const int top=limit(cut,projectY(floorY+512,frontScale));
        const int bottom=limit(cut,projectY(floorY,frontScale));
        const int edge=projectY(floorY+512,scale(back));
        // Only the portion in front of the billboard can mask it.
        // A tread extending behind it intersects at the subject plane.
        if (d<subjectDepth)
            visible=limit(visible,back<=subjectDepth ? edge : subjectEdge);
        int a=limit(cut,edge);
        const auto* texture=textures::column(railDetail[(u>>4)&127]);
        constexpr int shift=16;
        for (int i=a;i<top;++i) data()[i]=3;
        const unsigned step=(d*recip*5)>>10;
        if (top<bottom) stripe(data()+top,texture,0,step<<shift,bottom-top);

        return a;
    }
};

TURN_CODE GBA_OPTIMIZE("Os") __attribute__((noinline)) int displays(Column& col,Ray ray,int depth,
                                                 int roomCut,int gap,[[maybe_unused]] int i) {
    const auto& eye=col.eye;
    const auto dx=ray.dx,dz=ray.dz;
    const auto tx=[&](int x) TURN_CODE {return rayLength(__builtin_abs(x-eye.x),dx);};
    const auto tz=[&](int z) TURN_CODE {return rayLength(__builtin_abs(z-eye.z),dz);};
    // The boom can pass above one display while looking
    // across the aisle at the other. Draw both intervals.
    const int edge=eastRail+192;
    const int begin=eye.x>=edge ? 0 : dx>0 ? tx(edge) : depth;
    const int end=dx<0 ? limit(depth,tx(edge)) : depth;
    if (begin<end) {
        int cut=dx<0 ? roomCut : gap;
        auto display=[&](int a,int b,int u) TURN_CODE {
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

GBA_OPTIMIZE("O3", "no-tree-loop-distribute-patterns") TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,int subjectDepth,uint32_t* out) {
#ifdef STAGE_CAMERA
    trace::eye=eye;
    trace::subject={};
    trace::wrongPanel=false;
#endif
    const int inv=fixedRatioQ16(1,eye.focal);
    Column col{eye,(inv*102+128)>>8,{},subjectDepth,0,80};
    col.subjectEdge=col.projectY(floorY+512,col.scale(subjectDepth));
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
        const auto tx=[&](int x) TURN_CODE {return rayLength(__builtin_abs(x-eye.x),dx);};
        const auto tz=[&](int z) TURN_CODE {return rayLength(__builtin_abs(z-eye.z),dz);};
#pragma GCC unroll 20
        for (int j=0;j<20;++j) col.samples[j]=0;
#ifdef STAGE_CAMERA
        trace::mark(i,0,80,trace::Plane,0);
#endif
        col.visible=80;
        int above=0;
        int room=origin, start=0, gap=80;
        int lookout=80, guards=80;
        unsigned seen=0;
        if (through && unsigned(eye.z+ray.zAt(crossing)-nearJamb)<unsigned(farJamb-nearJamb)) {
            if (lintel) {
                const int u=panelIndex(center+half-eye.z-ray.zAt(crossing),crossing,eye.focal);
                col.face(arch[u],crossing,0,lintel);
#ifdef STAGE_CAMERA
                trace::mark(i,0,lintel,trace::Arch,crossing);
#endif
                if (crossing<subjectDepth) above=lintel;
                start=lintel;
            }
            room=1;
            seen=1;
        }
        // Walk strictly forward through the two possible partitions.
        // The same face and texture coordinate are used from either side.
        for (;;) {
            seen|=1u<<room;
            int xEnd=room==0 ? (dx>0 ? wall : -half) :
                           room==1 ? (dx>0 ? east : wall) :
                           shutterCenter+(dx>0 ? half : -half);
            int zEnd=room==0 ? (dz>0 ? endWall : 0) :
                           room==1 ? (dz>0 ? north : southWall) :
                           (dz>0 ? stockEnd : north);
            // The two exposed sides of the step into the display
            // recess meet at (recess,aisle). Test the ray against
            // that corner before selecting a terminal face.
            if (room==1) {
                const int cross=(eye.z-aisle)*dx-(eye.x-recess)*dz;
                if (eye.x>=recess && dx<0 && cross>0) xEnd=recess;
                else if (dz<0 && (dx<0 || (eye.x<recess && cross<=0))) zEnd=aisle;
            }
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
            } else if (room==1 && (dx>0 || eye.x>eastCounter || eye.z<south ||
                       (eye.x>recess && dz<0 && (eye.x-recess)*dz<(eye.z-south)*dx))) {
                // A ray leaving the displays' depth range before
                // reaching their side cannot see any part of them.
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
            const auto& shelves=room==0 ? arcade : room==1 ? gallery : terminal;
            const uint16_t* panel;
            int next=-1;
            if (alongX && xEnd==wall) {
                const int u=panelIndex(center+half-coord,depth,eye.focal);
                panel=&arch[u];
                if (coord>=nearJamb && coord<farJamb) next=1-room;
            } else if (!alongX && zEnd==north && coord>=shutterCenter-half) {
                const int u=panelIndex(coord-shutterCenter+half,depth,eye.focal);
                panel=&door[u];
                if (coord>=shutterCenter+shutter.left && coord<shutterCenter+shutter.right)
                    next=3-room;
            } else if ((!room && !alongX && zEnd==endWall) ||
                       (room==1 && alongX && xEnd==east)) {
                // End caps have a fixed normal. A strafe must never select
                // a different elevation on the far side of the centre ray.
                const int u=room ? center-coord : coord;
                panel=&shelves[panelIndex(half+u,depth,eye.focal)];
            } else if (!alongX && (zEnd==0 || zEnd==stockEnd)) {
                const int u=zEnd ? coord-shutterCenter : -coord;
                panel=&shelves[panelIndex(half+u,depth,eye.focal,zEnd==stockEnd)];
            } else {
                const int side=room==1 ? dz<0 : dx>0;
                const int along=room==1 ? coord-wall : room==2 ? coord-north : coord;
                const int u=((along*(room==1 ? 683 : 780))>>16)&63;
                panel=&(distant ? farElevation : elevation)[(room==1)*128+side*64+u];
            }
#ifdef STAGE_CAMERA
            // A terminal must not switch panels with the ray tangent.
            if ((!room && !alongX && dz>0) || (room==1 && alongX && dx>0)) {
                int faceU=room ? center-coord : coord;
                trace::wrongPanel |= panel!=&shelves[panelIndex(half+faceU,depth,eye.focal)];
            }
            const int surface=alongX && xEnd==wall ? int(trace::Arch) :
                              !alongX && zEnd==north ? int(trace::Door) : trace::ArcadeWall+room;
            trace::mark(i,first,limit(next<0 ? bottom : col.projectY(gate.top,scale),gap),
                        surface,depth);
#endif
            if (next<0) {
                if (depth<subjectDepth) col.visible=0;
                col.face(*panel,depth,first,limit(bottom,gap));
                break;
            }
            const int lintel=col.projectY(gate.top,scale);
            col.face(*panel,depth,first,limit(lintel,gap));
            if (depth<subjectDepth) above=lintel;
            start=lintel;
            room=next;
        }
        runner[i]={uint8_t(above),uint8_t(col.visible)};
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
        // Assign halfwords directly. A ten-byte aggregate copy would
        // call the external memcpy routine on every scanline.
        auto& window=frame.window[y];
        window.win0H=window.win0V=0;
        window.win1H=240;
        window.win1V=160;
        window.winIn=0x3400;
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

// Actor sorting and mosaic alignment are complete. Use the hardware
// origin and matrix so the mask follows even a shifted or magnified pose.
// Leave the turn overlay loaded for the following scenery pass.
GBA_COLD_CODE void finishRunner(ObjFrame& page,SpriteDiagnostics& diag,unsigned reserved) {
    for (unsigned i=0;i<page.actorCount;++i) {
        auto& o=page.oam[i];
        const unsigned pose=(o.attr2&1023)-RunnerTile;
        if (pose>=sizeof(runner64::ids)/sizeof(runner64::ids[0]) || (o.attr1>>14)!=3) continue;
        const int left=o.attr1&511, top=o.attr0&255;
        const auto* matrix=page.oam+4*((o.attr1>>9)&31);
        RunnerClip clip;
        loadTurn();
        const int x=left+64-(left>=256 ? 512 : 0), y=top+64-(top>128 ? 256 : 0);
        const int a=matrix[0].affine, d=matrix[3].affine;
        projectClip(clip,x,y,a,d);
        o.attr2=(o.attr2&~1023u)|streamRunner(page,pose,clip);
        if (!clip.clear) {
            const int step=(o.attr0&tonc::ObjMosaic::mask) ? 2 : 1;
            const unsigned previous=page.entryCount;
            repairRunner(page,pose,clip,x,y,a,d,step,reserved);
            if (page.entryCount!=previous) publishRunnerEdges(page,diag,i,previous);
        }
        return;
    }
#if defined(SYS_GBA) && defined(RENDER_BENCHMARK)
    runnerUpload[0]=runnerUpload[1]=0;
#endif
}

GBA_COLD_CODE void draw(const View& eye,int subjectDepth,ObjFrame& page,RenderFrame& frame,
                        LightingFrame& lights,MapDepthFrame& depth) {
    loadTurn();
    planes(eye,frame,lights,depth);
    rasterElbow(eye,subjectDepth,page.words);
}
}
#endif
