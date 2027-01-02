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
#include "system/RunnerTiles.hpp"
#include "system/TurnTiles.hpp"
namespace turns::elbow {
// One translation unit owns the private kernels below. Their section
// attributes and load order follow the overlay layout in RenderCode.
#ifdef SYS_GBA
extern "C" {
extern unsigned __cover_start[], __shelf_begin[], __common_begin[];
extern const unsigned __load_start_iwram3[], __load_stop_iwram3[];
extern const unsigned __load_start_iwram6[], __load_stop_iwram6[];
#ifndef SHOP_LONGPLAY
extern const unsigned __load_start_iwram5[], __load_stop_iwram5[];
extern unsigned __flat_end[], __detail_begin[];
#endif
}
#endif
EWRAM_SCRATCH RaySpan runner[120];
EWRAM_SCRATCH Sight sight[121];
#ifdef SHOP_EXPOSURE
EWRAM_BSS bool fullPairs;
#endif
namespace {
static_assert(gate.left==-gate.right && half==3072 && gate.top-floorY==1600);
static_assert(nearJamb>northRail+northWidth && farJamb<endWall);

#ifdef SYS_GBA
#define PROJECT_CODE GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb")))
#else
#define PROJECT_CODE
#endif

#include "ShopColumns.hpp"
#include "ShopRays.hpp"
#include "SalesFloor.hpp"
#ifndef SHOP_EXPOSURE
#include "SurfaceOwnership.hpp"
#endif
#include "StockAccents.hpp"
#include "MiddleHall.hpp"
#include "ShopStairs.hpp"

#ifdef SHOP_LONGPLAY
GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
#else
GBA_OPTIMIZE("Os", "no-tree-loop-distribute-patterns")
#endif
TURN_CODE __attribute__((noinline)) void rasterElbow(const View& eye,int subjectDepth,
        ObjFrame& page,int inv) {
    Column col{eye,(inv*102+128)>>8,{},subjectDepth,0,80,nullptr,0};
    auto* out=page.words;
    col.room=2;
    const int x=eye.x-shutterCenter,z=eye.z-north+shutter.z;
    const int signZ=z<eastAt(27) ? p12 : -21*256;
    const int signDepth=__builtin_abs(z-signZ);
    Drapes fabric;
    fabric.prepare(col,z);
    Flight flight;
    flight.prepare(x,z);
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
    bool installed=false;
#endif
#ifndef SHOP_EXPOSURE
    const bool straight=!eye.sine || !eye.cosine;
#endif
#ifndef SHOP_LONGPLAY
    // The two axis numerators are linear across every planar span.
    // Advance to the leading boundary, then the actual sample centre.
    int xPlane=eye.sine*eye.focal-120*eye.cosine;
    int zPlane=eye.cosine*eye.focal+120*eye.sine;
#ifdef SHOP_EXPOSURE
    const auto strip=samplingPlan.strip[eye.rayEdge];
    const bool margins=eye.rayEdge<60;
#endif
#endif
#ifndef SHOP_EXPOSURE
    const auto mount=shopArt::mount;
    unsigned previous=0;
#endif
    unsigned active=0;
    for (int i=0;i<120;++i) {
        // Use the same sample for paired color and guard masks.
#ifdef SHOP_LONGPLAY
        const bool pair=paired(i,eye.rayEdge);
        const int q=((2*i+int(pair)-119)*inv)>>8;
        const int dx=(eye.sine*256+eye.cosine*q)>>12;
        const int dz=(eye.cosine*256-eye.sine*q)>>12;
#else
#ifdef SHOP_EXPOSURE
        const bool pair=unsigned(i-strip.start)>=strip.width && (!margins || unsigned(i-2)<116);
#else
        constexpr bool pair=true;
#endif
        const int stepX=pair ? 2*eye.cosine : eye.cosine;
        const int stepZ=pair ? 2*eye.sine : eye.sine;
        col.nx=xPlane+stepX;
        col.nz=zPlane-stepZ;
        xPlane+=2*stepX;
        zPlane-=2*stepZ;
        const int dx=(((col.nx>>4)*inv)+32768)>>16;
        const int dz=(((col.nz>>4)*inv)+32768)>>16;
#endif
        const Ray ray{dx,dz};
        col.ray=ray;
#ifndef SHOP_EXPOSURE
        col.split=0;
        col.step.first=-1;
#endif

        // Opposing counters can occupy the same depth interval.
        // Fetch each reciprocal once for all of those intersections.
        const int ix=table.inverse(__builtin_abs(dx)), iz=dz==256 ? 256 : table.inverse(__builtin_abs(dz));
        col.inverseX=ix;
        col.inverseZ=iz;
#if !defined(SHOP_LONGPLAY) && defined(SYS_GBA)
        auto* clear=col.samples;
        asm volatile("mov r0,#0\n"
                     "mov r1,#0\n"
                     "mov r2,#0\n"
                     "mov r3,#0\n"
                     ".rept 5\n"
                     "stmia %0!,{r0-r3}\n"
                     ".endr" : "+&r"(clear) : : "r0","r1","r2","r3","memory");
#else
#pragma GCC unroll 20
        for (int j=0;j<20;++j) col.samples[j]=0;
#endif
#ifdef STAGE_CAMERA
        audit::mark(i,0,80,audit::Plane,0);
#endif
        col.hits=page.portal.words+i*stride;
        col.count=0; col.column=i; col.bottom=col.front=80; col.farFloor=0;

        col.visible=80;
        // A cutaway may start outside the room. The face in the
        // direction of travel is the far boundary, never the near jamb.
        unsigned ax=opaque[1][i],az=opaque[0][i];
#ifdef SHOP_LONGPLAY
        constexpr int planeShift=3;
#else
        constexpr int planeShift=10;
#endif
        const int gapX=ax==~0u ? __builtin_abs((dx>0 ? rightEdge : leftEdge)-x) : int(ax>>planeShift);
        const int gapZ=az==~0u ? __builtin_abs((dz>0 ? exitEdge : rearEdge)-z) : int(az>>planeShift);
        const int sx=dx ? (unsigned(gapX)*ix+128)>>8 : 65535;
        const int sz=dz ? (unsigned(gapZ)*iz+128)>>8 : 65535;
        int stop=limit(sx,sz);
        bool side=sx<sz;
        unsigned block=side ? ax : az;
#ifndef SHOP_LONGPLAY
        const unsigned host=block&127;
        if (block!=~0u) block=(block>>7)&7;
#endif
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
#ifdef SHOP_LONGPLAY
            const int id=(key-1)>>1;
#else
            const unsigned fixtureKey=key-1;
#endif
            key=f.next;
            const int d=(unsigned(f.offset)*(across ? ix : iz)+128)>>8;
            if (d>=stop) continue;
            int k=count++;
#ifdef SHOP_LONGPLAY
            while (k && hits[k-1].d>d) { hits[k]=hits[k-1]; --k; }
            hits[k]={uint16_t(d),uint8_t(id),across};
#else
            while (k && int(hits[k-1]>>16)>d) { hits[k]=hits[k-1]; --k; }
            hits[k]=(unsigned(d)<<16)|fixtureKey;
#endif
        }
        col.hits[0]=stop;
        if (stop<subjectDepth) col.visible=0;
#ifndef SHOP_EXPOSURE
        col.visibleRight=col.visible;
#endif
        int scale=col.scale(stop);
#ifndef SHOP_EXPOSURE
        int slope=0;
        col.position=2*i+int(pair)-119;
        col.returnGap=0;
        // Project before clipping against nearer lids and treads. This
        // also handles a visible strip of wall above an intervening case.
        // The winding, texture phase and occlusion depth still belong to
        // this ray. A new face immediately supplies a different slope.
        if (straight && side==bool(eye.cosine)) {
            const unsigned gap=side ? gapX : gapZ;
            if (gap>=32 && gap<=12288) {
                const int px=__builtin_abs(2*i+int(pair)-119);
                col.returnGap=gap;
                slope=table.scale[(gap+4)>>3];
                scale=(px*slope+128)>>8;
            }
        }
#endif
        const int first=col.projectY(eye.roof,scale);
        // The reciprocal rounds depth for projection. It must not
        // move neighbouring samples to opposite sides of a material
        // boundary. Use the exact plane on the wall's normal axis.
        const int wallZ=z+(side ? ray.zAt(stop) : dz<0 ? -gapZ : gapZ);
        const int wallX=x+(!side ? ray.xAt(stop) : dx<0 ? -gapX : gapX);
        if (!side && az==~0u && dz>0 && wallX<northAt(70) && wallX>northAt(73))
            block=4; // East service gate opposite the fenced west arm.
        int end=col.projectY(eye.deck,scale);
#ifndef SHOP_EXPOSURE
        const int deckEnd=end;
#endif
        if (count) end=paintBoxes(col,hits,count,end);
        // On an axial climb the highest nose is also the farthest.
        // If it projects below the viewport, all stair samples are
        // offscreen. Intersect the wall with the visible landing only.
#ifndef SHOP_EXPOSURE
        if (eye.apron>eye.deck && eye.split>=160)
            end=limit(col.bottom,col.farFloor ? col.farFloor : col.projectY(eye.apron,scale));
        else
#endif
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
        {
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
            if (!installed) { installSteps(); installed=true; }
#endif
            end=stairs(col,wallX,wallZ,end,flight,scale);
        }
        // Texture V belongs to the wall. A moving eye crossing a
        // stair nose must never move the CRT bezels or neon tubes.
        col.base=wallZ>=stairStart || wallX<p08 ? lidY : floorY;
#ifndef SHOP_LONGPLAY
        if (shopArt::hasFinish(host,side,wallZ))
            shopArt::finish(col,host,side,side ? wallZ : wallX,stop,first,end);
        else
#endif
        {
        const int along=side ? wallZ+(wallZ<p07 ? 94*256 : 64*256) : wallX;

        const int u=((along*(pier ? 1748 : 780))>>16)&63;
        const int winding=side ? dx>0 : dz<0;
        const int tex=winding ? 63-u : u;
#ifdef SHOP_LONGPLAY
        unsigned panel=((tex>>1)<<6)|((tex&1)<<1);
        if (wallZ>=p07) panel|=32768;
        else if (!eye.fastStock) panel|=16384;
        if (wallZ>=p09) panel+=2048;
        if (block!=~0u && (block&6)) panel=32768u|(panel&2047u)|((block&6)==2 ? 0 : (block&6)==4 ? 6144 : 4096);
#else
        unsigned panel=wallZ>=p07 ? ((tex>>1)<<6)|((tex&1)<<1)|4 :
                       sides[pier ? 0 : 1][stop>eye.focal*32][winding][tex];
        if (wallZ>=p09) panel+=pier ? 2048 : 4096;
        if (block!=~0u && (block&6))
            panel=((tex>>1)<<6)|((tex&1)<<1)|4|((block&6)==2 ? 10240 : (block&6)==4 ? 8192 : 6144);
#ifndef SHOP_EXPOSURE
        panel|=(block!=~0u && (block&6) ? 1u :
                wallZ>=p09 && pier ? 1u : pier || wallZ>=p07 ? 3u : 1u+winding)<<16;
#endif
#endif
#ifdef SHOP_EXPOSURE
        col.exposure=light::walls[0].side[winding][((along>>8)&127)]+14;
#endif
        if (side && ax==~0u && dx<0) marketView(col,stop,wallZ,end);
        else col.face(panel,stop,first,end);
        }
        if ((z<fabric.hi && wallZ>fabric.lo) || (z>fabric.lo && wallZ<fabric.hi))
            awning(col,x,z,wallZ,fabric);
        if (eye.header && (eye.sine ?
            (z<signZ ? wallZ>=signZ : wallZ<=signZ) :
            signDepth<stop && unsigned(x+ray.xAt(signDepth)+(signZ==p12 ? 49 : 9)*256)<8*256)) marquee(col);
#ifndef SHOP_LONGPLAY
#ifdef SHOP_EXPOSURE
        if (shopArt::visible[i]) shopArt::mounts(col,x,z,stop);
#else
        if (unsigned(i-mount.first)<mount.width) shopArt::mounts(col,x,z,stop);
#endif
#endif
#ifndef SHOP_EXPOSURE
        // RaySpan is one aligned word. Store both visibility bounds
        // and clear the contact mask in one EWRAM transaction.
        static_assert(sizeof(RaySpan)==4 && alignof(RaySpan)==4);
        const unsigned span=unsigned(col.visible)<<8;
        __builtin_memcpy(&runner[i],&span,4);
        const unsigned rightSpan=unsigned(col.visibleRight)<<8;
        __builtin_memcpy(&runner[i+1],&rightSpan,4);
#else
        constexpr int above=0;
        const RaySpan span={uint8_t(above),uint8_t(col.visible),{}};
        runner[i]=span;
        if (pair) runner[i+1]=span;
#endif
#ifndef SHOP_EXPOSURE
        auto* dst=out+columnOffset(i);
        const int lower=lowerOffset(i);
        packColumn(col.samples,dst,lower);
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
#ifndef SHOP_EXPOSURE
            col.hits[stride]=col.hits[0];
#else
            if (col.count>=stride) sight[i+1]=sight[i];
#ifdef SHOP_LONGPLAY
            for (int k=limit(col.count,stride-1);k>=0;--k) col.hits[stride+k]=col.hits[k];
#else
            auto* twins=col.hits+stride;
            twins[0]=col.hits[0];
            if (col.count) {
                twins[1]=col.hits[1];
                for (int k=limit(col.count,stride-1);k>=2;--k) twins[k]=col.hits[k];
            }
#endif
#endif
#ifdef STAGE_CAMERA
            for (int y=0;y<80;++y) {
                audit::owner[y][i+1]=audit::owner[y][i];
                audit::distance[y][i+1]=audit::distance[y][i];
            }
#endif
#ifndef SHOP_EXPOSURE
            if (col.split) splitCases(col,dst);
            if (col.step.first>=0 || (first<end && ((slope && (first || deckEnd<=col.bottom)) ||
                              (col.split && col.bottom==end && (col.limitY[0]>end || col.limitY[1]>end)))))
                splitWall(col,dst,slope,first,end,deckEnd);
            // Compare the nearest painted face, ignoring fully clipped cases.
            // Reserve the unprojected slot for the outer room boundary.
            const unsigned owner=col.count ? col.frontFace :
                (unsigned(stop)<<16)|(host<boxCount ? 2*host+side : 2*boxCount);
            if (i && ((owner^previous)&255)) corner(page,i,previous,owner);
            previous=owner;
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

#include "PlaneProjection.hpp"

// Actor sorting and mosaic alignment are complete. Use the hardware
// origin and matrix so the mask follows even a shifted or magnified pose.
// Cartridge streams runner tiles from a separate overlay after actor admission.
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
#if defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
        renderCode::load(__load_start_iwram5,__load_stop_iwram5);
#else
        loadTurn();
#endif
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

#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
#include "AxialPlanes.hpp"
#endif

#ifndef SHOP_EXPOSURE
// Cache the finished scenery, including corrections and their revised
// portal openings. Never cache actor repairs, shadows or the HUD.
// Copy at most one eighth of the colour page per update, with identical quality from the very first draw.
// The floor, depths, lights and all actor transforms are built every tick.
namespace {
struct Still {
    unsigned color[WallWordCapacity], hits[720], mask[120], extra[363];
    View pose;
    int depth, zone, part;
    static constexpr int slices=8;
    static_assert(WallWordCapacity%slices==0);
    bool matches(const View& v,int d) const {
        return pose.x==v.x && pose.z==v.z && pose.y==v.y &&
            pose.cosine==v.cosine && pose.sine==v.sine && pose.deck==v.deck &&
            pose.roof==v.roof && pose.split==v.split && pose.apron==v.apron &&
            pose.cutRoom==v.cutRoom && pose.endInset==v.endInset &&
            pose.horizon==v.horizon && pose.focal==v.focal &&
            pose.cutaway==v.cutaway && pose.extraCut[0]==v.extraCut[0] &&
            pose.extraCut[1]==v.extraCut[1] && zone==int(bank) && depth==d;
    }
    static void transfer(unsigned* save,void* live,int length,bool restore) {
        auto* buf=static_cast<unsigned*>(live);
#ifdef SYS_GBA
        if (restore) renderCode::copy(save,save+length,buf);
        else renderCode::copy(buf,buf+length,save);
#else
        if (restore) __builtin_memcpy(buf,save,4*length);
        else __builtin_memcpy(save,buf,4*length);
#endif
    }
    PROJECT_CODE bool reuse(const View& v,int d,ObjFrame& page) {
        if (!matches(v,d)) {
            pose=v; depth=d; zone=int(bank); part=-1;
            return false;
        }
        if (part!=slices+3) return false;
        transfer(color,page.words,page.wallWordCount,true);
        transfer(hits,page.portal.words,720,true);
        transfer(mask,runner,120,true);
        transfer(extra,sight,363,true);
        return true;
    }
    PROJECT_CODE void save(ObjFrame& page) {
        int i=part++;
        if (i<0) return;
        if (i<slices) {
            constexpr int n=WallWordCapacity/slices;
            transfer(color+i*n,page.words+i*n,n,false);
        } else if (i<slices+2) {
            const int start=(i-slices)*360;
            transfer(hits+start,page.portal.words+start,360,false);
        } else {
            transfer(mask,runner,120,false);
            transfer(extra,sight,363,false);
        }
    }
};
static_assert(sizeof(runner)==120*4 && sizeof(sight)==363*4);
EWRAM_BSS Still still{};
}
#endif
PROJECT_CODE void draw(const View& camera,int subjectDepth,ObjFrame& page,RenderFrame& frame,
                        LightingFrame& lights,MapDepthFrame& depth) {
#ifdef SHOP_EXPOSURE
    loadTurn();
#endif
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
#ifndef SHOP_EXPOSURE
        // The two five-step flights are in one room. Moving the eye
        // across their landings must never lift the entire ceiling.
        eye.roof=ceilingY+(f.axis==1 ? 20*treadRise : f.axis==3 ? 15*treadRise : 0);
#else
        eye.roof=ceilingY+(f.axis==1 ? 20*treadRise : f.axis==3 ? 15*treadRise :
                         f.axis==2 && x>=p08 ? 0 : f.axis || z>=stairStart ? 5*treadRise : 0);
#endif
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
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
    // Project the front deck once, including at a two-deck window.
    // The back deck uses the very same resident paving pages.
    const bool axial=(!eye.sine || !eye.cosine) && eye.horizon>=-225 && eye.horizon<159;
    auto* start=axial ? __flat_end : __detail_begin;
    renderCode::copy(__load_start_iwram6+(start-__cover_start),__load_stop_iwram6,start);
    Paving patch{};
    if (dual) eye.deck=split.low;
    if (axial) axialPlanes(eye,frame,lights,depth,page,patch,nullptr);
    else planes(eye,frame,lights,depth,nullptr);
#else
    if (dual) eye.deck=split.low;
#if defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
    renderCode::copy(__load_start_iwram6,__load_stop_iwram6,__cover_start);
#endif
    planes(eye,frame,lights,depth,nullptr);
#endif
    if (dual) {
        eye.deck=split.high;
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
        if (axial) axialPlanes(eye,frame,lights,depth,page,patch,&split);
        else
#endif
        planes(eye,frame,lights,depth,&split);
        eye.deck=deck;
        // VBlank programs row zero before arming the window stream.
        frame.window[0].win0V=160;
        frame.window[0].winIn=0x3438;
    }
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
    renderCode::copy(__load_start_iwram6,__load_stop_iwram6,__cover_start);
#endif
#ifndef SHOP_LONGPLAY
    constexpr int firstDetail=96;
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
    if (!axial) {
#else
    Paving patch{};
    {
#endif
        const auto& row=frame.affine[159];
        patch=Paving(page,(row.bg2X+120*row.bg2Pa)>>8,(row.bg2Y+120*row.bg2Pc)>>8,
                        __builtin_abs(row.bg2Pa)>__builtin_abs(row.bg2Pc));
        nearFloor(frame,lights,false,patch,firstDetail);
        if (dual) nearFloor(frame,lights,true,patch,firstDetail);
    }
#endif
    headerBand.step=0;
    const int inv=fixedRatioQ16(1,eye.focal);
    const int z=eye.z+shutter.z-north;
#ifdef SHOP_EXPOSURE
    // Exposure pairs rays for nearby cover. The affine floor stays
    // independent on all 160 rows, including during quarter turns.
    eye.rayEdge=camera.doubled ? 54 : outerRays;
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
#else
    eye.rayEdge=60;
#endif
    eye.header=eye.sine || ((((z<eastAt(27) ? p12 : -21*256)-z)^eye.cosine)>=0);
#ifndef SHOP_LONGPLAY
    if (z>=eastAt(27)) eye.header=false;
#endif
    // A sign wholly above the frame need not be intersected on each
    // ray. Bound the farthest corner by its Manhattan distance, with
    // slack for quantized bearings and the reciprocal table.
    if (z<eastAt(27) && eye.y<floorY+15*256) {
        const int reach=__builtin_abs(z-p12)+__builtin_abs(eye.x-shutterCenter+45*256)+5*256;
        if ((floorY+15*256-eye.y)*eye.focal>(eye.horizon+2)*reach)
            eye.header=false;
    }
#ifndef SHOP_EXPOSURE
    if (still.reuse(eye,subjectDepth,page)) return;
    // The prefix is only needed for rasterization. Cached poses still
    // rebuild their affine rows, lighting and actor composition.
    loadTurn();
#ifdef SYS_GBA
    renderCode::copy(__load_start_iwram6,__load_start_iwram6+(__detail_begin-__cover_start),__cover_start);
#endif
    {
#endif
        projectBoxes(eye,inv);
#ifdef SYS_GBA
#ifndef SHOP_EXPOSURE
        // The projecting sign can be visible from either side of partition 9.
        auto* target=eye.x<shutterCenter || shopArt::mount.width ? __shelf_begin : __common_begin;
        renderCode::copy(__load_start_iwram3+(target-__cover_start),__load_stop_iwram3,target);
#else
        renderCode::copy(__load_start_iwram3,__load_stop_iwram3,__cover_start);
#endif
#endif
#ifndef SHOP_EXPOSURE
        rasterElbow(eye,subjectDepth,page,inv);
    }
    still.save(page);
#else
    rasterElbow(eye,subjectDepth,page,inv);
#endif
}
#undef PROJECT_CODE
}
#endif
