#include "Elbow.hpp"
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
#include "Workspace.hpp"
#include "game/generated/runner_art.gen.hpp"
#include "math/division.hpp"
#include "system/Optimize.hpp"
#include "system/TurnTiles.hpp"

namespace turns::elbow {
namespace {
struct Footprint {
    int x,y,rx,ry;
};
constexpr int smaller(int a,int b) { return a<b ? a : b; }
constexpr int larger(int a,int b) { return a>b ? a : b; }

// Environmental contacts use the same cell and horizontal sign as the OBJ.
// Aiming elevations share the support of their level key.
GBA_OPTIMIZE("Os")
Footprint footprint(unsigned base,const SpritePlan& plan,int scale) {
    constexpr unsigned crouch=45, sprint=crouch+2, motion=sprint+36, cover=motion+4;
#ifdef SHOP_LONGPLAY
    static_assert(sizeof(runner64::footprints)==4*(cover+62));
#else
    static_assert(sizeof(runner64::footprints)==4*(cover+62+72));
#endif
    unsigned key=0;
#ifdef SHOP_TEAM
    if (plan.fullBody && !plan.scene && !plan.raise && base==13)
        base=plan.sprinting ? 5 : plan.gait<4 ? 1 : 0;
#endif
    if (plan.coverPose) key=cover+plan.coverPose-1;
    else if (!plan.raise) {
#ifndef SHOP_LONGPLAY
        const int cell=plan.inclineCell(base);
        if (cell>=0) key=cover+62+cell;
        else
#endif
        if (base<5 || base==7 || base==8) key=5*plan.runnerView+(base ? plan.gait+1 : 0);
        else if (base<7) key=sprint+4*plan.runnerView+plan.gait;
        else if (base<11) key=crouch+base-9;
        else if (base<13) key=motion+plan.gait;
    }
#ifdef SHOP_TEAM
    const auto* p=plan.scene ? (plan.playingKane ? runner64::partnerSupport : runner64::sceneSupport)
        +4*plan.sceneIndex() :
        (plan.playingKane ? runner64::partnerFootprints : runner64::footprints)+4*key;
#else
    const auto* p=runner64::footprints+4*key;
#endif
    const bool left=
#ifdef SHOP_TEAM
        plan.scene ? plan.reflected :
#endif
        !plan.coverPose && plan.mirrorAim();
    const int sign=left ? -1 : 1;
    return {(int8_t(p[0])*sign*scale+128)>>8,(p[1]*scale+128)>>8,
            smaller(32,(p[2]*scale+128)>>8),smaller(16,(p[3]*scale+128)>>8)};
}

// The wall plane is transposed. Modify only the packed build page, never
// the cached stripe which will also be used by neighboring columns.
GBA_OPTIMIZE("Os") __attribute__((noinline))
void shadeTop(ObjFrame& page,const Footprint& f,bool pairedRays) {
    const int first=larger(0,(f.x-f.rx)>>1), end=smaller(120,(f.x+f.rx+1)>>1);
    // Vertical half chord of the unit circle, in sixteenths. One
    // lookup per ray, then work in complete or partial tile rows.
    static constexpr uint8_t chord[]={16,16,16,16,15,15,15,14,14,13,12,12,11,9,8,6,0};
    // The stair raster always duplicates adjacent columns. Shade
    // both from the same midpoint and reuse the packed result.
    const int step=udiv(4096,f.rx);
    const int stride=pairedRays ? 2 : 1;
    for (int i=pairedRays ? first&~1 : first;i<end;i+=stride) {
        const auto span=runner[i].surface;
        if (span.top==span.bottom) continue;
        const int dx=__builtin_abs(2*i+stride-f.x);
        if (dx>=f.rx) continue;
        const int h=(chord[(dx*step+128)>>8]*f.ry+8)>>4;
        int y=larger(span.top,(f.y-h)>>1);
        const int endY=smaller(span.bottom,(f.y+h)>>1);
        while (y<endY) {
            const int n=smaller(endY-y,8-(y&7));
#ifdef SHOP_EXPOSURE
            // Independent 4-bit lanes. Round up so the darkest ink
            // remains opaque, with no borrow between adjacent texels.
            const int at=(i>>3)*32+(i&7)+(y>>5)*512+((y>>3)&3)*8;
            auto& word=page.words[at];
            const unsigned mask=(~0u>>(32-4*n))<<(4*(y&7));
            word-=((word>>1)&0x77777777u)&mask;
            if (pairedRays) page.words[at+1]=word;
#else
            const int at=columnOffset(i)+bandOffset(y,lowerOffset(i));
            auto* dst=reinterpret_cast<uint8_t*>(page.words+at)+(y&7);
            for (int j=0;j<n;++j) {
                const unsigned gray=dst[j]-32;
                if (gray<25) dst[j]-=(gray*3+4)>>3;
                if (pairedRays) dst[j+8]=dst[j];
            }
#endif
            y+=n;
        }
    }
}

struct Guard { uint8_t x,y,width; };

// First try the smallest affine box enclosing the footprint, then a
// regular mask. A failed charge never consumes a matrix or an entry.
GBA_OPTIMIZE("Os")
bool add(ObjFrame& page,SpriteDiagnostics& diag,int x,int y,int width,bool mosaic,
         int rx=0,int ry=0) {
    const bool affine=rx!=0;
    const bool twice=rx>width/2 || ry>width/4;
    const int box=width<<twice;
    if (mosaic) { x&=~1; y&=~1; }
    if (affine && page.matrixCount==MaxObjAffineMatrices) return false;
    if (!chargeContact(y-box/4,box/2,objCycles(box,affine))) return false;
    auto& o=page.oam[page.entryCount++];
    o.attr0=0x4400|(mosaic ? 0x1000 : 0)|((y-box/4)&255);
    o.attr1=(width==32 ? 0x8000 : 0)|((x-box/2)&511);
    if (affine) {
        // Shared 32x16 source. Round inverse scale up to stay inside the box.
        static constexpr struct Inverse {
            int16_t x[33]{},y[17]{};
            constexpr Inverse() {
                for (int i=1;i<=32;++i) x[i]=(4095+i)/i;
                for (int i=1;i<=16;++i) y[i]=(2047+i)/i;
            }
        } inverse{};
        const int a=inverse.x[rx], d=inverse.y[ry];
        const unsigned matrix=internMatrix(page,{int16_t(a),0,0,int16_t(d)});
        o.attr0|=twice ? 0x300 : 0x100;
        o.attr1|=matrix<<9;
    }
    o.attr2=0x1400|(generated::assets::shadowTile+(width==32 ? 2 : 0));
    ++diag.shadows;
    return true;
}

GBA_COLD_CODE GBA_OPTIMIZE("Os")
void floorContacts(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
                   const View& v,const Mobj& player,const Mobj& actor) {
    // Reproject the support before aim offset or lift, using the same
    // constrained foreground depth as the actor on a short camera boom.
    const int z=actor.z.raw();
    const int x=actor.x.raw()-(plan.raise ? plan.shoulderQ8+plan.yaw/16 : 0);
    const int ground=player.sector<2 ? floorY : player.y.raw()-plan.airborneLiftQ8;
    const int scale=fixedRatioQ16(v.focal,z);
    const int cx=120+((x*scale+32768)>>16);
    const int cy=v.horizon+(((v.y-ground)*scale+32768)>>16);
    const auto& map=level::runtime;
    const auto& frame=map.spriteFrames[map.spriteStates[player.state].frame];
    const unsigned base=(map.spritePatches[frame.patches[0]].tileIndex-RunnerTile)/16;
    const int size=map.thingTypes[player.type].sizeYQ8;
    auto f=footprint(base,plan,smaller(512,larger(192,(size*scale+8192)>>14)));
    const int lift=player.y.raw()-ground;
    const int behind=player.z.raw()-(player.sector ? shop::secondExit-eastWidth : northRail);
    const int width=player.sector ? eastWidth : northWidth;
    const bool rail=player.sector<2 && player.y.raw()>=railY && behind>=-128 && behind<width+128;
    const int clearance=rail ? player.y.raw()-railY : lift;
    const int shrink=smaller(96,larger(0,clearance)>>1);
    f.x=cx+((f.x*(256-shrink))>>8);
    f.y=cy-f.y;
    f.rx=larger(5,(f.rx*(256-shrink)+128)>>8);
    f.ry=larger(3,(f.ry*(256-shrink)+128)>>8);
    if (rail) {
        auto cap=f;
        cap.y=v.horizon+(((v.y-railY)*scale+32768)>>16);
        shadeTop(page,cap,false);
        if (behind>=0 && behind<width) return;
    } else if (v.climbing) {
        shadeTop(page,f,true);
        // Above the aisle the grade is entirely scenery. A floor OBJ
        // there can only leak onto the open side of the staircase.
        if (ground>kitchen::base) return;
    }
    if (f.x+f.rx<=0 || f.x-f.rx>=240 || f.y+f.ry<=0 || f.y-f.ry>=160 ||
        page.entryCount+plan.overlayEntries>=MaxObjEntries) return;
    // Reject a fully hidden contact at the jamb. A partly visible mask
    // stays behind the opaque scenery and is clipped by OBJ priority.
    const int mid=smaller(119,larger(0,f.x>>1));
    if (2*runner[mid].bottom<=f.y-f.ry || 2*runner[mid].top>=f.y+f.ry) return;
    const bool mosaic=plan.doubleContacts;
    if (add(page,diag,f.x,f.y,32,mosaic,f.rx,f.ry)) return;
    if ((f.rx>16 || f.ry>8) &&
        add(page,diag,f.x,f.y,32,mosaic,smaller(16,f.rx),smaller(8,f.ry))) return;
    if (!add(page,diag,f.x,f.y,32,mosaic)) add(page,diag,f.x,f.y,16,mosaic);
}
}

// Consume ray hits before the runner upload reuses them. All mandatory
// cut-edge repairs get their entries, matrices and rows before contacts.
GBA_OPTIMIZE("Os")
void finishActors(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
                  const View& v,const Mobj* actors,const Mobj& player) {
    Guard guards[sizeof(plan.guardDrop)/sizeof(*plan.guardDrop)];
    unsigned count=0;
    bool subject=false;
    if (plan.contacts) for (unsigned j=0;j<diag.admittedObjects;++j) {
        const auto slot=workspace::storage.actors.admitted[j].id;
        if (slot==plan.subject) { subject=!plan.subjectLiftQ8; continue; }
        const auto& m=actors[slot];
        if (plan.guardDrop[slot] || m.y.raw()>floorY) continue;
        const int z=m.z.raw();
        const int y=v.horizon+sdiv((v.y-m.y.raw())*v.focal+z/2,z);
        if (unsigned(y)>=160) continue;
        const int x=120+sdiv(m.x.raw()*v.focal,z);
        if (unsigned(x)>=240) continue;
        const auto span=opening(page,x/2,z,plan.counterEdges[slot]);
        if (y/2>=span.top && y/2<span.bottom)
            guards[count++]={uint8_t(x),uint8_t(y),uint8_t(z<8*256 ? 32 : 16)};
    }
    finishRunner(page,diag,plan);
    if (subject) floorContacts(page,diag,plan,v,player,actors[plan.subject]);
    for (unsigned j=0;j<count && page.entryCount+plan.overlayEntries<MaxObjEntries;++j) {
        const auto g=guards[j];
        add(page,diag,g.x,g.y,g.width,plan.doubleContacts);
    }
    const auto& scratch=workspace::storage.actors;
    for (int i=0;i<scratch.count;++i)
        diag.peakCycles=larger(diag.peakCycles,scratch.runs[i].cost);
    diag.entries=page.entryCount;
    diag.matrices=page.matrixCount;
    diag.visiblePrimitives=page.actorCount+diag.shadows;
}
}
#endif
