#include "Elbow.hpp"
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
#include "Workspace.hpp"
#include "VisibilityTrace.hpp"
#include "system/ActorTiles.hpp"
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
            }
#endif
            y+=n;
        }
    }
}

#ifdef SHOP_VISIBILITY_TRACE
visibility::Slot* contact;
#endif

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
        const int a=inverse.x[rx<<(width==16)], d=inverse.y[ry<<(width==16)];
        const unsigned matrix=internMatrix(page,{int16_t(a),0,0,int16_t(d)});
        o.attr0|=twice ? 0x300 : 0x100;
        o.attr1|=matrix<<9;
    }
    o.attr2=0x1400|(generated::assets::shadowTile+(width==32 ? 2 : 0));
    ++diag.shadows;
#ifdef SHOP_VISIBILITY_TRACE
    contact->shadow="ok";
#endif
    return true;
}

// Longplay reuses the resident space freed by the inspection clipper.
// Keep these helpers out of the per-frame actor overlay transfer.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
#define CONTACT_CODE __attribute__((section(".iwram"),long_call))
#elif defined(SYS_GBA)
#define CONTACT_CODE __attribute__((section(".iwram9"),long_call))
#else
#define CONTACT_CODE
#endif

struct Floor {
    const View& eye;
    const RenderFrame& frame;
    const MapDepthFrame& depth;

    // Invert planes() at this row. Reject the ceiling and other landings.
    // Allow a quarter step for the quantized reciprocal and distance.
    bool matches(int y,int ground,int distance) const {
        const int error=(distance>>8)*(y-eye.horizon)-(eye.y-ground)*eye.focal;
        return y>eye.horizon && __builtin_abs(error)<eye.focal*(treadRise/4);
    }
};

// A normal OBJ can cover 32x16 at a quarter of the row cost of an
// expanded affine one. Store one bit per pixel until the final box fits.
struct Mask {
    uint32_t rows[16];
    int top,left,dx,dy;
    static unsigned below(int x) {
        return x<=0 ? 0 : x>=32 ? ~0u : (1u<<x)-1;
    }
    GBA_OPTIMIZE("Os") __attribute__((noinline))
    CONTACT_CODE bool clip(const Floor& floor,const Footprint& f, int ground,
              const uint8_t* cuts,int firstRay,int last,bool flat) {
        top=f.y-8;
        left=f.x-16;
        const int rx=smaller(16,f.rx), ry=smaller(8,f.ry);
        const int first=larger(0,f.x-rx), end=smaller(240,f.x+rx);
        // End each pair of columns at its own counter or jamb. Keep
        // disjoint gaps even if the ray through the pivot is blocked.
        unsigned stop[16]{};
        unsigned open=below(end-left)&~below(first-left);
        for (int i=first>>1;2*i<end;++i) {
            const int bottom=cuts[i-firstRay];
            const int b=larger(0,bottom-top);
            if (b<16) {
                const int x=2*i-left;
                stop[b]|=x<0 ? 1u : 3u<<x;
            }
        }
        static constexpr uint8_t chord[]={16,16,16,16,15,15,15,14,14,13,12,12,11,9,8,6,0};
        static constexpr uint16_t steps[]={0,2048,1024,682,512,409,341,292,256};
        const int step=steps[ry];
        unsigned any=0;
#ifdef SHOP_VISIBILITY_TRACE
        bool deck=false;
#endif
        __builtin_memset(rows,0,sizeof(rows));
        for (int row=0;row<16 && top+row<last;++row) {
            open&=~stop[row];
            const int y=top+row;
            auto& ink=rows[row];

            const int dy=__builtin_abs(2*row-15);
            if (unsigned(y)>=160 || dy>=2*ry) continue;
            const int inset=16-((rx*chord[(dy*step+128)>>8]+8)>>4);
            ink=open&((~0u>>inset>>inset)<<inset);
            if (flat) { any|=ink; continue; }
            const auto d=floor.depth.rows[y];
            unsigned plane=0;
            if (floor.matches(y,ground,d.frontQ16)) plane=~0u;
            if (floor.frame.flags[y]&2) {
                const auto split=floor.frame.window[y].win0H;
                const unsigned back=below((split&255)-left)&~below((split>>8)-left);
                plane&=~back;
                if (floor.matches(y,ground,d.backQ16)) plane|=back;
            }
#ifdef SHOP_VISIBILITY_TRACE
            deck|=plane!=0;
#endif
            ink&=plane;
            any|=ink;
        }
#ifdef SHOP_VISIBILITY_TRACE
        if (!any && !flat && !deck) contact->shadow="deck";
#endif
        return any;
    }

    void fit(int width,int height,int radius,int rise) {
        dx=16-width/2;
        dy=8-height/2;
        if (width==32 || (rows[8]&(1u<<16))) return;
        if (width>=2*radius && height>=2*rise) return;
        // Keep a visible kernel even with the pivot behind a case.
        int y=8;
        while (!rows[y]) y=y>7 ? 15-y : 16-y;
        const auto row=rows[y];
        const int x=row&65535 ? 31-__builtin_clz(row&65535) : __builtin_ctz(row);
        dx=smaller(32-width,larger(0,x-width/2));
        dy=smaller(16-height,larger(0,y-height/2));
    }
    GBA_OPTIMIZE("Os") __attribute__((noinline))
    CONTACT_CODE void write(ObjFrame& page,int width,int height) const {
        auto& o=page.oam[page.entryCount++];
        o.attr0=(width==height ? 0x400 : width==8 ? 0x8400 : 0x4400)|((top+dy)&255);
        o.attr1=(width==32 ? (height==8 ? 0x4000 : 0x8000) : width==height && width==16 ? 0x4000 : 0)|((left+dx)&511);
        o.attr2=0x1400|(FirstStreamTile+(page.wallWordCount+page.fragmentWords)/8);
        auto* dst=actorFragments(page)+page.fragmentWords;
        for (int y=dy;y<dy+height;y+=8) for (int x=dx;x<dx+width;x+=8)
            for (int j=y;j<y+8;++j) {
                unsigned bits=(rows[j]>>x)&255;
                bits=(bits|(bits<<12))&0x000f000fu;
                bits=(bits|(bits<<6))&0x03030303u;
                *dst++=(bits|(bits<<3))&0x11111111u;
            }
        page.fragmentWords+=width*height/8;
#ifdef SHOP_VISIBILITY_TRACE
        contact->width=smaller(width,contact->width);
        contact->height=smaller(height,contact->height);
#endif
    }
};

#undef CONTACT_CODE

// Horizontal radius at the centre of each pixel row. Use the same curve
// for every tile, including the tiles on opposite sides of the centre.
constexpr int chord(int rx,int ry,int y) {
    int x=rx;
    while (x && (2*x-1)*(2*x-1)*ry*ry+(2*y+1)*(2*y+1)*rx*rx>4*rx*rx*ry*ry) --x;
    return x;
}

// Prepack the common close-up half at compile time. In a crowded aisle
// there isn't enough time to rasterize two bodies during the same tic.
struct HalfOval {
    uint32_t words[64]{};
    constexpr HalfOval(int rx) {
        for (int y=0;y<8;++y) {
            const int span=chord(rx,8,y);
            for (int x=0;x<span;++x) {
                const unsigned bit=1u<<(4*(x&7));
                words[(x&~7)+7-y]|=bit;
                words[32+(x&~7)+y]|=bit;
            }
        }
    }
};

GBA_OPTIMIZE("Os") __attribute__((noinline))
bool oval(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
          Footprint f,int pending,int budget) {
    // A single affine OBJ was too small or too expensive. Share the
    // right half's tiles with the left half via horizontal reflection.
    const int half=smaller(64,budget/16*8);
    f.rx=smaller(f.rx,half);
    if (f.rx<=16) return false;
    const int padded=(f.rx+7)&~7;
    const int blocks=padded==32 ? 1 : padded==56 ? 3 : 2;
    if (page.entryCount+plan.overlayEntries+pending+2*blocks>MaxObjEntries ||
        page.fragmentWords+2*padded+8*pending>int(FragmentWords) ||
        !chargeContact(f.y-8,16,2*padded)) return false;
    Mask m;
    m.top=f.y-8;
    m.dx=m.dy=0;
    int spans[8];
    const bool packed=f.ry==8 && padded==32;
    if (!packed) {
        // Normalize the same curve to Q8 for the less common sizes.
        static constexpr struct Profile {
            uint16_t span[9][8]{};
            constexpr Profile() {
                for (int ry=1;ry<=8;++ry)
                    for (int i=0;i<ry;++i) span[ry][i]=chord(256,ry,i);
            }
        } profile{};
        spans[0]=f.rx;
        for (int i=1;i<8;++i) spans[i]=(f.rx*profile.span[f.ry][i]+128)>>8;
    }
    for (int x=0;x<padded;) {
        const int width=padded-x>=32 ? 32 : padded-x>=16 ? 16 : 8;
        if (packed) {
            static constexpr HalfOval halves[]={25,26,27,28,29,30,31,32};
            auto& o=page.oam[page.entryCount++];
            o.attr0=0x4400|(m.top&255);
            o.attr1=0x8000|(f.x&511);
            o.attr2=0x1400|(FirstStreamTile+(page.wallWordCount+page.fragmentWords)/8);
            __builtin_memcpy(actorFragments(page)+page.fragmentWords,halves[f.rx-25].words,256);
            page.fragmentWords+=64;
        } else {
            m.left=f.x+x;
            for (int i=0;i<8;++i) m.rows[7-i]=m.rows[8+i]=Mask::below(spans[i]-x);
            m.write(page,width,16);
        }
        const auto& src=page.oam[page.entryCount-1];
        auto& mirror=page.oam[page.entryCount++];
        mirror.attr0=src.attr0;
        mirror.attr1=(src.attr1&0xc000)|0x1000|((f.x-x-width)&511);
        mirror.attr2=src.attr2;
        x+=width;
    }
    ++diag.shadows;
#ifdef SHOP_VISIBILITY_TRACE
    contact->shadow="ok";
    contact->width=2*f.rx;
    contact->height=2*f.ry;
#endif
    return true;
}

// The actor overlay is live until finishRunner starts the runner upload.
// Group duplicated rays without losing the opening on either side of a jamb.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((section(".iwram1"),long_call))
#elif defined(SYS_GBA)
__attribute__((section(".iwram9"),long_call))
#endif
GBA_OPTIMIZE("Os") __attribute__((noinline))
Span clipRays(const ObjFrame& page,int first,int end,int z,int edge,uint8_t* cuts) {
    int lo=160,hi=0;
    for (int i=first;i<end;++i) {
        const int b=2*(z ? opening(page,i,z,edge).bottom : runner[i].bottom);
        *cuts++=b;
#ifdef SHOP_EXPOSURE
        if (!(i&1) && (fullPairs || paired(i))) { *cuts++=b; ++i; }
#endif
        lo=smaller(lo,b);
        hi=larger(hi,b);
    }
    return {uint8_t(lo),uint8_t(hi)};
}

#ifdef SHOP_TEAM
#ifdef SYS_GBA
__attribute__((section(".iwram9"),long_call))
#endif
__attribute__((noinline)) int roomAt(int first,int end) {
    const auto& a=workspace::storage.actors;
    int peak=0;
    // Foot contacts usually touch the last few runs.
    const auto* p=a.runs+a.count;
    while (p!=a.runs && p->first>first) {
        --p;
        if (p->first<end) peak=larger(peak,p->cost);
    }
    return ObjScanlineCycles-peak;
}
#endif

// An opaque wall occludes the runner mask down to the foot of
// the wall. If it ends sooner, clip explicitly to the runner rays.
GBA_OPTIMIZE("Os") __attribute__((noinline))
bool hidesRemainder(const ObjFrame& page,int first,int end,int bottom) {
    const int y=(bottom-1)>>1;
    for (int i=first;2*i<end;++i) {
        if (2*runner[i].bottom>=bottom) continue;
#ifdef SHOP_EXPOSURE
        const int at=(i>>3)*32+(i&7)+(y>>5)*512+((y>>3)&3)*8;
        if (!((page.words[at]>>(4*(y&7)))&15)) return false;
#else
        const int at=columnOffset(i)+bandOffset(y,lowerOffset(i));
        if (!reinterpret_cast<const uint8_t*>(page.words+at)[y&7]) return false;
#endif
    }
    return true;
}

GBA_OPTIMIZE("Os") __attribute__((noinline))
void place(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
           const Floor& floor,Footprint f,int ground,int z,unsigned slot,int pending) {
    const bool subject=slot==plan.subject;
    if (plan.doubleContacts) { f.x&=~1; f.y&=~1; }
#ifdef SHOP_VISIBILITY_TRACE
    contact=&visibility::slots[slot];
    contact->cx=f.x;
    contact->cy=f.y;
    contact->width=2*f.rx;
    contact->height=2*f.ry;
    contact->shadow="offscreen";
#endif
    if (f.x+f.rx<=0 || f.x-f.rx>=240 || f.y+f.ry<=0 || f.y-f.ry>=160) return;
#ifdef SHOP_VISIBILITY_TRACE
    contact->shadow="entries";
#endif
    if (page.entryCount+plan.overlayEntries+pending>=MaxObjEntries) return;
#ifdef SHOP_VISIBILITY_TRACE
    contact->shadow="blocked";
#endif
    const int first=larger(0,f.x-f.rx), end=smaller(240,f.x+f.rx);
    const int top=larger(0,f.y-f.ry), bottom=smaller(160,f.y+f.ry);
    const int box=f.rx<=8 && f.ry<=4 ? 16 : 32;
    // No contact can land on an intermediate stair. The opaque stair
    // overlay covers the risers and its treads are not affine receivers.
    const auto& a0=floor.depth.rows[top];
    const auto& a1=floor.depth.rows[bottom-1];
    const bool firstDeck=floor.matches(top,ground,a0.frontQ16);
    const bool lastDeck=floor.matches(bottom-1,ground,a1.frontQ16);
    bool flat=firstDeck && lastDeck;
    if (floor.frame.flags[bottom-1]&2) {
        const int back=!flat;
        if (back && !floor.matches(bottom-1,ground,a1.backQ16)) {
#ifdef SHOP_VISIBILITY_TRACE
            contact->shadow="deck";
#endif
            return;
        }
        flat=renderLeft(floor.frame,top,back)<=first && renderLeft(floor.frame,bottom-1,back)<=first &&
             renderRight(floor.frame,top,back)>=end && renderRight(floor.frame,bottom-1,back)>=end;
    } else if (!firstDeck && !lastDeck && top>floor.eye.horizon) {
#ifdef SHOP_VISIBILITY_TRACE
        contact->shadow="deck";
#endif
        return;
    }
    uint8_t cuts[121];
    const auto bounds=clipRays(page,first/2,(end+1)/2,subject ? 0 : z,plan.counterEdges[slot],cuts);
    const int lo=bounds.top,hi=bounds.bottom;
    if (hi<=top) return;
    if (subject && flat && (lo>=bottom || hidesRemainder(page,first/2,end,bottom))) {
        if (add(page,diag,f.x,f.y,32,plan.doubleContacts,f.rx,f.ry)) return;
        if (f.ry>=8 && f.rx>=16 && add(page,diag,f.x,f.y,32,plan.doubleContacts)) return;
        if (f.ry>=4 && f.rx>=8 && add(page,diag,f.x,f.y,16,plan.doubleContacts)) return;
    }
    // Budget a tile and a plain eight-pixel row for later contacts.
    const auto& a=workspace::storage.actors;
#ifdef SHOP_TEAM
    int room=roomAt(f.y-8,f.y+8);
#else
    int room=ObjScanlineCycles;
    for (int i=0;i<a.count;++i)
        if (a.runs[i].first<f.y+8 && a.runs[i+1].first>f.y-8)
            room=smaller(room,ObjScanlineCycles-a.runs[i].cost);
#endif
    room=larger(8,room-pending*8);
    if (!subject && f.rx>16) {
        if (flat && lo>=bottom && f.rx<=32 && room>=objCycles(64)) {
            // The double-size affine box also charges the eight rows
            // above and below the ink. Preserve later contacts there.
#ifdef SHOP_TEAM
            const bool fits=roomAt(f.y-16,f.y+16)>=objCycles(64)+8*pending;
#else
            bool fits=true;
            for (int i=0;i<a.count;++i)
                if (a.runs[i].first<f.y+16 && a.runs[i+1].first>f.y-16 &&
                    a.runs[i].cost+objCycles(64)+8*pending>ObjScanlineCycles) fits=false;
#endif
            if (fits && add(page,diag,f.x,f.y,32,plan.doubleContacts,f.rx,f.ry)) return;
        }
        if (flat && lo<bottom && f.ry>=4 && f.y<164) {
            // Find the exposed part of the support at a counter. Fit one
            // oval to the longest uninterrupted interval, never across a gap.
            int left=first, start=first, span=0;
            const int edge=smaller(160,f.y+4);
            while (left<end) {
                if (cuts[left/2-first/2]<edge) { left=(left|1)+1; continue; }
                int right=left;
                while (right<end && cuts[right/2-first/2]>=edge) right=(right|1)+1;
                right=smaller(right,end);
                if (right-left>span) { start=left; span=right-left; }
                left=right;
            }
            const int center=start+span/2;
            // A sliver at the edge must not consume the expanded box
            // needed by the next body on the same rows.
            const int rx=smaller(span/2,room>=objCycles(64)+64 ? 32 : 16);
            if (span>=32 && room>=objCycles(32) && add(page,diag,center,f.y,32,false,rx,4)) {
#ifdef SHOP_VISIBILITY_TRACE
                contact->cx=center;
                contact->width=2*rx;
                contact->height=8;
#endif
                return;
            }
            if (span>=16 && room>=16 && add(page,diag,center,f.y,16,false)) {
#ifdef SHOP_VISIBILITY_TRACE
                contact->cx=center;
                contact->width=16;
                contact->height=8;
#endif
                return;
            }
        }
        // Keep a wide contact on the same floor and within four
        // pixels of the support when an outer row is already full.
        if (flat && f.ry==8 && room<64 && lo>=bottom) {
            int low=f.y-11,high=f.y-4;
            for (int i=0;i<a.count;++i) {
                if (a.runs[i].cost+64+8>ObjScanlineCycles) {
                    if (a.runs[i].first<=f.y) low=larger(low,a.runs[i+1].first);
                    else high=smaller(high,a.runs[i].first-16);
                }
            }
            const int start=larger(low,smaller(high,f.y-8));
            const int edge=smaller(159,larger(0,start<f.y-8 ? start : start+15));
            if (low<=high && (start+16<=lo || lo==160) && !(floor.frame.flags[edge]&2) &&
                floor.matches(edge,ground,floor.depth.rows[edge].frontQ16)) {
                f.y=start+8;
#ifdef SHOP_VISIBILITY_TRACE
                contact->cy=f.y;
#endif
                room=64;
            }
        }
        if (flat && lo>=bottom &&
            oval(page,diag,plan,f,pending,room+(pending>1 ? 8 : 0))) return;
        // Clamp an offscreen pivot without reading beyond the ray span.
        if (f.x<0) f.x=end-16;
        if (f.x>=240) f.x=first+16;
#ifdef SHOP_VISIBILITY_TRACE
        contact->width=32;
#endif
        f.rx=16;
    }
    if (flat && !subject && lo>=bottom && (end-first>16 || f.rx<=8)) {
        if (2*f.rx==box && 4*f.ry==box && box<=room &&
            add(page,diag,f.x,f.y,box,plan.doubleContacts)) return;
        // The partner is admitted before guards. Leave room for a broad
        // grounded pose if their contact rows coincide.
        if (objCycles(box)+(slot>=3 && pending ? 32 : 0)<=room &&
            add(page,diag,f.x,f.y,box,plan.doubleContacts,f.rx,f.ry)) return;
    }
    Mask mask;
    if (!mask.clip(floor,f,ground,cuts,first/2,smaller(bottom,hi),flat)) return;
    // Trim fully blocked outer rays before choosing the hardware box.
    // A visible sliver by a case often needs only one tile.
    int begin=0,limit=(end-1)/2-first/2;
    while (cuts[begin]<=top) ++begin;
    while (cuts[limit]<=top) --limit;
    const int span=smaller(end,(first&~1)+2*limit+2)-larger(first,(first&~1)+2*begin);
    int width=span<=8 ? 8 : span<=16 ? 16 : box;
    if (slot>=3 && !subject && pending && room<88 && mask.rows[8])
        width=smaller(width,16);
    // If an expensive row clips the hardware box, preserve its span by
    // taking an eight-row slice through the footprint. Pick the nearest
    // available band containing the support line. Never move the ink.
    if (width==32 && room<32 && mask.rows[8] &&
        page.fragmentWords+32+8*pending<=int(FragmentWords)) {
        int low=1, high=8;
        for (int i=0;i<a.count;++i) {
            if (a.runs[i].cost+32<=ObjScanlineCycles) {
                if (pending>1 && a.runs[i].cost+40>ObjScanlineCycles && a.runs[i].first<f.y)
                    low=larger(low,smaller(8,a.runs[i+1].first-mask.top));
                continue;
            }
            if (a.runs[i].first<=f.y)
                low=larger(low,a.runs[i+1].first-mask.top);
            else high=smaller(high,a.runs[i].first-mask.top-8);
        }
        if (low<=high) {
            mask.dx=0;
            mask.dy=smaller(high,larger(low,4));
            if (chargeContact(mask.top+mask.dy,8,32)) {
                mask.write(page,32,8);
                ++diag.shadows;
#ifdef SHOP_VISIBILITY_TRACE
                contact->shadow="ok";
#endif
                return;
            }
        }
    }
    for (;width>=8;width/=2) {
        // A partner close to the lens can overlap the next body's
        // upper rows. Use its central eight rows on a crowded floor.
        const bool strip=width>=16 && slot>=3 && !subject && pending && room<96 && f.ry<=6 && mask.rows[8];
        const int h=!strip && (width==32 || (width==16 && f.ry>4)) ? 16 : 8;
        if (page.fragmentWords+width*h/8+8*pending>int(FragmentWords)) {
#ifdef SHOP_VISIBILITY_TRACE
            contact->shadow="tiles";
#endif
            continue;
        }
        mask.fit(width,h,f.rx,f.ry);
        if (width>room || !chargeContact(mask.top+mask.dy,h,width)) {
#ifdef SHOP_VISIBILITY_TRACE
            contact->shadow="row";
#endif
            continue;
        }
        mask.write(page,width,h);
        ++diag.shadows;
#ifdef SHOP_VISIBILITY_TRACE
        contact->shadow="ok";
#endif
        return;
    }
}

GBA_COLD_CODE GBA_OPTIMIZE("Os")
void floorContacts(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
                   const View& v,const Mobj& player,const Mobj& actor,const Floor& floor) {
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
    }
    place(page,diag,plan,floor,f,ground,z,plan.subject,0);
}
}

#ifdef SHOP_TEAM
#ifdef SYS_GBA
__attribute__((section(".iwram"),long_call))
#endif
__attribute__((noinline)) int rowPeak() {
    const auto& a=workspace::storage.actors;
    int peak=0;
    for (const auto* p=a.runs;p!=a.runs+a.count;++p)
        peak=larger(peak,p->cost);
    return peak;
}
#endif

GBA_OPTIMIZE("Os")
void finishActors(ObjFrame& page,SpriteDiagnostics& diag,const SpritePlan& plan,
                  const View& v,const Mobj* actors,const Mobj& player,
                  const RenderFrame& frame,const MapDepthFrame& depth) {
    const Floor floor{v,frame,depth};
    bool subject=false;
    int pending=diag.admittedObjects;
    if (plan.contacts) for (unsigned j=0;j<diag.admittedObjects;++j) {
        const auto slot=workspace::storage.actors.admitted[j].id;
        if (slot==plan.subject) { subject=!plan.subjectLiftQ8; continue; }
        const auto& m=actors[slot];
        const int z=m.z.raw();
        const int scale=fixedRatioQ16(v.focal,z);
        // The runner and guards use the same 64-pixel support space.
        // Keep subpixel placement through projection, including reflection.
        const int size=level::runtime.thingTypes[m.type].sizeYQ8;
        const int poseScale=smaller(512,(size*scale+8192)>>14);
        GuardSupport guide{0,8,3};
#if defined(SHOP_TEAM) || defined(SHOP_LONGPLAY)
        if (slot<3) {
            const auto& art=plan.guardArt[slot];
            // A settled pose rests on its lower torso, not on the foot
            // pivot of the standing drawing. Match the projected sprite
            // transform, including the signed pivot offset on reflection.
            if ((plan.guardBodies&(1u<<slot)) && art.patch &&
                art.patch->bottom-art.patch->top<=10) {
                const auto& patch=*art.patch;
                const int unit=(size*scale+4096)>>13;
                const int sign=art.mirror ? -1 : 1;
                const int x=120+((m.x.raw()*scale+32768)>>16)
                    +((sign*(patch.left+patch.right-32)*unit+256)>>9);
                const int base=v.horizon+(((v.y-m.y.raw())*scale+32768)>>16);
                const int y=base-(((patch.pivotY-patch.bottom)*unit+128)>>8)-larger(0,(unit*3-1536+256)>>9);
                const int rx=larger(2,((patch.right-patch.left)*unit*13+4096)>>13);
                const int ry=smaller(8,larger(2,((patch.bottom-patch.top)*unit+512)>>10));
                place(page,diag,plan,floor,{x,y,rx,ry},m.y.raw(),z,slot,--pending);
                continue;
            }
            guide=art.support;
            if (art.mirror) guide.x=-guide.x;
        }
#endif
        const int x=120+((m.x.raw()*scale+guide.x*poseScale*256+32768)>>16);
        const int y=v.horizon+(((v.y-m.y.raw())*scale+32768)>>16);
        // A standing pose only needs one cell for the feet.
        const int rx=smaller(16,larger(2,(guide.rx*poseScale+128)>>8));
        const int ry=smaller(8,larger(1,(guide.ry*poseScale+128)>>8));
        place(page,diag,plan,floor,{x,y,rx,ry},m.y.raw(),z,slot,--pending);
    }
    if (subject) floorContacts(page,diag,plan,v,player,actors[plan.subject],floor);
    // Insert runner repairs beside the actor, ahead of the wall and
    // contact suffix. The host upload can now reuse the scenery rays.
    finishRunner(page,diag,plan);
#ifdef SHOP_TEAM
    diag.peakCycles=rowPeak();
#else
    const auto& scratch=workspace::storage.actors;
    for (int i=0;i<scratch.count;++i)
        diag.peakCycles=larger(diag.peakCycles,scratch.runs[i].cost);
#endif
    diag.entries=page.entryCount;
    diag.matrices=page.matrixCount;
    diag.fragmentBytes=page.fragmentWords*4;
    diag.visiblePrimitives=page.actorCount+diag.shadows;
}
}
#endif
