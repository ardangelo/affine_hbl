// Store each projected face in its opening column. The raster unlinks
// it at the far edge. IDs remain stable for cover, cutaways and shots.
constexpr int boxCount=panelCount;
static_assert(2*boxCount<255);
#ifdef SYS_GBA
#define SALES_CODE __attribute__((section(".iwram6"),noinline,target("thumb"))) GBA_OPTIMIZE("Os")
#else
#define SALES_CODE
#endif
#ifndef SHOP_EXPOSURE
// First paired ray at or beyond the native crossing. Preserve the
// original crossing too, to test the half nearest each visible corner.
constexpr int sampleEdge(int k) { return ((k+1)>>2)*2; }
struct Corners { uint8_t lo,hi; };
EWRAM_BSS Corners endpoints[2*boxCount+1];
#endif
#include "ShopMaterials.hpp"
#ifdef SHOP_LONGPLAY
struct FaceSpan {
#else
struct alignas(4) FaceSpan {
#endif
    uint16_t offset;
    uint8_t end,next;
};
EWRAM_BSS FaceSpan distances[1+2*boxCount];
// Only the nearest X and Z planes can win the opaque depth test.
// Compare perpendicular offsets once, before applying the ray reciprocals.
inline auto& opaque=workspace::storage.scenery.opaque;
#ifndef SHOP_LONGPLAY
// Inverse depth of an axis-aligned plane is linear across the screen.
// Store slopes by plane, never by column. Entry chooses the visible
// face. Exit uses the nearer of the two opposite planes.
struct CaseLines {
    struct Axis { unsigned near,minus,plus; };
    Axis x,z;
    int joint;
};
// Only low fixtures need plane equations. Keep the authored id for
// contacts, clips and shots, with dense storage for the projected runs.
struct Cases {
    uint8_t slot[boxCount]{};
    int count=0;
    constexpr Cases() {
        for (int i=0;i<boxCount;++i) if (lowPanel(i)) slot[i]=count++;
    }
};
constexpr Cases cases{};
EWRAM_BSS CaseLines lines[cases.count];
inline CaseLines& caseLine(int i) { return lines[cases.slot[i]]; }
struct LineTable {
    // Q22 reciprocal of the perpendicular distance. Keep every Q8
    // position through the first 64 units, including sideways views.
    unsigned inv[16384]{};
    constexpr LineTable() {
        for (int j=1;j<16384;++j) inv[j]=((1<<22)+j/2)/j;
    }
    __attribute__((always_inline)) unsigned get(int d) const {
        return d<16384 ? inv[d<4 ? 4 : d] : (inv[limit(4095,(d+8)>>4)]+8)>>4;
    }
};
constexpr LineTable gradients{};
struct CaseLight {
    uint8_t ramp[65][3]{};
    constexpr CaseLight() {
        for (int i=0;i<=64;++i) {
            const int g=light::gain[i];
            ramp[i][0]=light::grade[(112*g+64)>>7];
            ramp[i][1]=light::grade[(124*g+64)>>7];
            ramp[i][2]=light::grade[(110*g+64)>>7];
        }
    }
};
constexpr CaseLight caseLight{};
SALES_CODE static void axis(CaseLines::Axis& q,int low,int high) {
    q.near=gradients.get(low>0 ? low : -high);
    q.minus=gradients.get(-low);
    q.plus=gradients.get(high);
}
SALES_CODE static void caseLines(int i,int l,int r,int a,int c) {
    auto& q=caseLine(i);
    axis(q.x,l,r);
    axis(q.z,a,c);
    if (i==3) q.joint=int(gradients.get(__builtin_abs((a+c)/2)))*(a+c<0 ? -1 : 1);
}
#endif
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
__attribute__((section(".iwram6"),noinline,target("arm"))) GBA_OPTIMIZE("Os")
#else
SALES_CODE
#endif
static void projectBoxes(const View& eye,int inv) {
#ifdef SHOP_LONGPLAY
    Projector view{eye,inv,{},{}};
    view.init();
#elif defined(SHOP_EXPOSURE)
    Projector view{eye,(unsigned(eye.rayEdge-60)<=9 || eye.rayEdge==192) && !eye.sine ? inv : 0};
#else
    Projector view{eye};
    (void)inv;
#endif
    const int x=eye.x-shutterCenter,z=eye.z+shutter.z-north;
#ifdef SHOP_LONGPLAY
    const int stride=eye.rayEdge==60 ? 2 : 1;
    for (int i=0;i<120;i+=stride) {
        sight[i].extra[0]=0;
        opaque[0][i]=opaque[1][i]=~0u;
    }
#else
#ifdef SHOP_EXPOSURE
    const auto band=samplingPlan.strip[eye.rayEdge];
    const int stride=eye.rayEdge>=60 ? 2 : 1;
#else
    constexpr int stride=2;
#endif
    auto clear=[](int lo,int hi,int step) __attribute__((always_inline)) {
        for (int i=lo;i<hi;i+=step) {
            sight[i].extra[0]=0;
#ifdef SHOP_EXPOSURE
            shopArt::visible[i]=0;
#endif
            opaque[0][i]=opaque[1][i]=~0u;
        }
    };
    clear(0,120,stride);
#ifdef SHOP_EXPOSURE
    if (stride==2) clear(band.start+1,band.start+band.width,2);
#endif
    shopArt::prepare(view,x,z);
#endif
    // Each portal and fixture shares the same angular half-space test.
    // Rays crossing either portal must fit through its two jambs.
#ifdef SHOP_EXPOSURE
    constexpr int width=120;
#else
    constexpr int width=240;
#endif
    struct Interval { int lo=0,hi=width; };
    Interval west,hall,east;
    auto gate=[&](Interval& opening,int at,int l,int r)
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
        __attribute__((section(".iwram6"),noinline,target("thumb"))) GBA_OPTIMIZE("Os")
#endif
    {
        const bool back=z>at;
        if (z!=at && (!view.clip({(back?r:l)-x,at-z},opening.lo,opening.hi) ||
             !view.clip({x-(back?l:r),z-at},opening.lo,opening.hi))) opening.hi=0;
    };
    int gx=(x+40*256)>>11,gz=(z+40*256)>>11;
    const uint8_t* mask=nullptr;
    const bool chute=z<eastAt(27) && x<p08;
    const bool foyer=x<northAt(55) && z<eastAt(36);
    const bool corridor=x<northAt(61) && z>=eastAt(85);
    if (foyer) hall.hi=east.hi=0;
    if (!foyer && !eye.cutaway && !eye.extraCut[0] && !eye.extraCut[1] && x<=20*256 && z<p09) {
        if (unsigned(gx)<12 && unsigned(gz)<21)
            mask=level::cameraPath::viewMask+9*level::cameraPath::viewOffsets[gz*12+gx];
        if (z<p07) gate(hall,p07,-2432,-128);
        west=east=hall;
        if (z>p07) gate(west,p07,-2432,-128);
        else west={};
        if (z<p09) {
            if (z<panels()[24].z0) gate(east,panels()[24].z0,2560,5120);
            gate(east,p09,2688,4992);
        } else east={};
    }
    if (!corridor && z>=p09 && !eye.cutaway && !eye.extraCut[0] && !eye.extraCut[1]) {
        if (unsigned(gx)<12 && unsigned(gz)<21)
            mask=level::cameraPath::viewMask+9*level::cameraPath::viewOffsets[gz*12+gx];
        gate(hall,p09,2688,4992);
        west=hall;
        gate(west,p07,-2432,-128);
    }
    // Neither end of the route sees around two blind corners.
    for (int i=chute ? 30 : corridor ? 40 : 0;i<boxCount;++i) {
        if (foyer && i==16) i=30;
#ifdef SHOP_LONGPLAY
        if (foyer && i==31) i=69;
#else
        // The approach sees wall 31 through the first doorway. Dropping
        // it replaces the shelves with a much deeper fallback plane.
        if (foyer && i==32) i=69;
#endif
        if (corridor && i==46) i=80;
        if (i==0 && west.lo>=west.hi) i=16;
        // The walls forming a doorway face the viewer *outside*
        // the aperture. Only fixtures beyond those walls are clipped.
        if (i==18 && hall.lo>=hall.hi) i=24;
        if (i==27 && hall.lo>=hall.hi) i=30;
        if (i==34 && east.lo>=east.hi) i=69;
        if (i==69 && (z>p07 || (!eye.sine && (eye.cosine>0 ? z>eastAt(36) : z<rearEdge)))) i=80;
        if (i==80 && z<p09) break;
        if (mask && i<69 && !(mask[i>>3]&(1u<<(i&7)))) continue;
        if ((i<32 ? eye.cutaway : eye.extraCut[i/32-1])&(1u<<(i&31))) continue;
        Interval range=i<16 ? west : i>=69 ? Interval{} : i>=34 ? east :
            ((i>=18 && i<24) || (i>=27 && i<30)) ? hall : Interval{};
        const auto& b=panels()[i];
        if (mask && i>=18 && i<30 && z<p07) {
            const int l=-128-x;
            if ((b.x0-x)*(panels()[17].z1-z)>l*((l>=0 ? b.z1 : b.z0)-z)) continue;
        }
        if (i>=34 && i<69 && mask && z<panels()[24].z0) {
            const int right=4992-x;
            if ((b.x0-x)*(p09-z)>right*((right>0 ? b.z1 : b.z0)-z)) continue;
            const int corner=2560-x;
            if ((b.x1-x)*(panels()[24].z0-z)<corner*((corner>0 ? b.z0 : b.z1)-z))
                continue;
        }
        const int l=b.x0-x,r=b.x1-x,a=b.z0-z,c=b.z1-z;
        if ((!eye.sine && (eye.cosine>0 ? c<=0 : a>=0)) ||
            (!eye.cosine && (eye.sine>0 ? r<=0 : l>=0))) continue;
        auto add=[&](int lo,int hi,bool side)
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
            __attribute__((section(".iwram6"),noinline,target("arm"))) GBA_OPTIMIZE("Os")
#endif
        {
#ifndef SHOP_EXPOSURE
            endpoints[2*i+int(side)]={uint8_t(lo),uint8_t(hi)};
            lo=sampleEdge(lo);
            hi=sampleEdge(hi);
#endif
            if (lo>=hi) return;
            unsigned key=1+2*i+int(side);
            auto& first=sight[lo].extra[0];
            int plane=side ? (l>0 ? l : r<0 ? -r : 0) : (a>0 ? a : c<0 ? -c : 0);
            if (!lowPanel(i)) {
                const unsigned material=i==75 || i==76 ? 2 : i==72 || i==80 ? 4 :
                                        i==69 || i==71 ? 6 : !!(fixture(i)&12);
                // Keep the old priority on a coplanar tie, then the fixture ID.
#ifdef SHOP_LONGPLAY
                const unsigned code=unsigned(plane)*8+material;
#else
                const unsigned code=(unsigned(plane)<<10)|(material<<7)|unsigned(i);
#endif
                auto* row=opaque[side];
#ifdef SHOP_LONGPLAY
                const int step=eye.rayEdge==60 ? 2 : 1;
                for (int j=lo;j<hi;j+=step)
                    if (row[j]>code) row[j]=code;
#else
#ifdef SHOP_EXPOSURE
                if (stride==2 && band.width) {
                    const int start=lo>band.start ? lo|1 : band.start+1;
                    const int end=limit(hi,band.start+band.width);
                    for (int j=start;j<end;j+=2)
                        if (row[j]>code) row[j]=code;
                    lo+=(lo&1);
                }
#endif
                for (int j=lo;j<hi;j+=stride)
                    if (row[j]>code) row[j]=code;
#endif
                return;
            }
            distances[key]={uint16_t(plane),uint8_t(hi),uint8_t(first)};
            first=key;
        };
        // The two facing sides share a corner. Clip the silhouette
        // once, then split at that corner. Ties belong to one side.
        const bool sx=l>0 || r<0, sz=a>0 || c<0;
        if (sx || sz) {
            const Point near={l>0 ? l : r,a>0 ? a : c};
            const Point along={near.x,a>0 ? c : a};
            const Point front={l>0 ? r : l,near.z};
            const bool sideFirst=(l>0)==(a>0);
            Point low=sideFirst ? along : front, high=sideFirst ? front : along;
            if (!sx) {
                low={a>0 ? l : r,near.z};
                high={a>0 ? r : l,near.z};
            } else if (!sz) {
                low={near.x,l>0 ? c : a};
                high={near.x,l>0 ? a : c};
            }
            int lo=range.lo,hi=range.hi;
            if (!view.clip(low,lo,hi) || !view.clip({-high.x,-high.z},lo,hi)) continue;
#ifdef SHOP_LONGPLAY
            auto edge=[&](int k) { return k+((k&1) && paired(k-1,eye.rayEdge)); };
            lo=edge(lo);
            hi=edge(hi);
#else
            if (lowPanel(i)) caseLines(i,l,r,a,c);
#endif
            if (sx && sz) {
                int mid=lo,h=hi;
                if (!view.clip(near,mid,h)) mid=hi;
#ifdef SHOP_LONGPLAY
                mid=edge(mid);
#endif
                add(lo,mid,sideFirst);
                add(mid,hi,!sideFirst);
            } else add(lo,hi,sx);
        }
        // The camera may pass over a counter. Its lid still begins
        // below the screen and ends at the real exit point on each ray.
        if (l<=0 && r>=0 && a<=0 && c>=0 && lowPanel(i)) {
#ifndef SHOP_LONGPLAY
            caseLines(i,l,r,a,c);
#endif
            add(0,width,false);
        }
    }
}

#ifdef SHOP_LONGPLAY
TURN_CODE __attribute__((noinline)) void coverStripe(uint8_t* dst,const uint8_t* ink,int u,
        unsigned v,unsigned dv,int count,const uint8_t* lut) {
    sampleRows<27>(dst,ink+((u>>1)<<5),v,dv,count,lut);
}
#else
inline void coverStripe(uint8_t* dst,const uint8_t* ink,int u,unsigned v,unsigned dv,
                        int count,const uint8_t* lut) {
#ifdef PRELIT_COLUMNS
    litRows<26>(dst,ink+(u<<6)+(lut-light::ink)*(caseBytes/16),v,dv,count);
#else
    stripe(dst,ink+(u<<6),v,dv,count,lut);
#endif
}
#endif

// The broader face carries the front artwork even when it runs along Z.
// Divide long runs into whole bays instead of stretching a single display.
struct FaceScale {
#ifdef SHOP_LONGPLAY
    int16_t x,z;
#else
    struct Axis { int16_t start,width,rate,mask; };
    Axis axis[2];
    const uint8_t* ink;
#endif
    constexpr static int rate(int width,bool front) {
        int bays=front ? (width+768)/1536 : 1;
        return ((front ? 64 : 32)*(bays ? bays : 1)<<16)/width;
    }
};
struct Kit {
    FaceScale face[boxCount]{};
    constexpr Kit() {
        for (int i=0;i<boxCount;++i) {
            if (!lowPanel(i)) continue;
            const auto& b=panels()[i];
            int x=b.x1-b.x0,z=b.z1-b.z0;
#ifdef SHOP_LONGPLAY
            face[i]={int16_t(FaceScale::rate(x,x>=z)),int16_t(FaceScale::rate(z,z>x))};
#else
#ifdef PRELIT_COLUMNS
            const auto* ink=litCases+6144*(i<int(sizeof(shopArt::caseStyle)) ? shopArt::caseStyle[i] :
                                          fixture(i)&2 ? 5 : 4);
#else
            const auto* ink=i<int(sizeof(shopArt::caseStyle)) ? shopArtCases+6144*shopArt::caseStyle[i] :
                            fixture(i)&2 ? rackInk : caseInk;
#endif
            face[i]={{{b.x0,int16_t(x),int16_t(FaceScale::rate(x,x>=z)),int16_t(x>=z ? 63 : 31)},
                      {b.z0,int16_t(z),int16_t(FaceScale::rate(z,z>x)),int16_t(z>x ? 63 : 31)}},ink};
#endif
        }
    }
};
constexpr Kit kit{};
#ifdef SHOP_LONGPLAY
struct Hit { uint16_t d; uint8_t id; bool side; };
#else
// Keep the sortable distance in the high half. One word transfers
// the whole hit when overlapping spans change order.
using Hit=unsigned;
#endif

#ifdef SYS_GBA
__attribute__((section(".iwram3"),noinline,target("arm")))
GBA_OPTIMIZE("O2")
#endif
static int paintBoxes(Column& col,const Hit* hits,int count,int end) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
#ifndef SHOP_LONGPLAY
    const int nx=(col.nx+256)>>9,nz=(col.nz+256)>>9;
    const int ax=__builtin_abs(nx),az=__builtin_abs(nz);
    auto toRow=[&](int h,unsigned slope) {
        const int scale=limit(slope>>11,1<<18);
        return (eye.horizon+((h*scale+8192)>>14))>>1;
    };
#endif
    int clip=80;
#ifndef SHOP_EXPOSURE
    int clipIn=80,clipOut=80;
    int viewIn=col.visible,viewOut=viewIn;
#endif
    for (int j=0;j<count && clip;++j) {
#ifdef SHOP_LONGPLAY
        const auto [d,id,side]=hits[j];
#else
        const unsigned id=(hits[j]>>1)&127;
        const int d=hits[j]>>16;
        const bool side=hits[j]&1;
#endif
        const bool warm=fixture(id)&2;
        const int plane=lid(id);
#ifdef SHOP_LONGPLAY
        const auto& b=panels()[id];
        const int width=b.x1-b.x0,depth=b.z1-b.z0;
        const int x=clamp(eye.x-shutterCenter+ray.xAt(d)-b.x0,width);
        const int z=clamp(eye.z+shutter.z-north+ray.zAt(d)-b.z0,depth);
        const int scale=col.scale(d);
        const int face=(eye.horizon+(((eye.y-plane)*scale+2048)>>12))>>1;
        const int height=(640*scale+4096)>>13;
        const int bottom=limit(clip,bound(face+height));
        const int top=eye.y>plane ? col.projectY(plane,col.scale(d+col.boxRun(x,z,width,depth))) : bound(face);
#else
        const auto& line=caseLine(id);
        const int h=eye.y-plane;
        const unsigned near=side ? line.x.near*ax : line.z.near*az;
        const int face=d ? toRow(h,near) : 80;
        const int foot=d ? toRow(h+640,near) : 80;
        const int height=foot-face;
        const int bottom=limit(clip,bound(foot));
        const unsigned exitX=(nx<0 ? line.x.minus : line.x.plus)*ax;
        const unsigned exitZ=(nz<0 ? line.z.minus : line.z.plus)*az;
        const int top=h>0 ? bound(toRow(h,exitX>exitZ ? exitX : exitZ)) : bound(face);
#endif
        if (top>=bottom) continue;
        const int seam=limit(bottom,bound(face));
#ifndef SHOP_LONGPLAY
        const auto* shade=caseLight.ramp[limit(64,(d+64)>>7)];
#endif
        if (seam<bottom) {
            const auto& f=kit.face[id];
#ifdef SHOP_LONGPLAY
            const int u=(side ? z*f.z : x*f.x)>>16;
            const int tex=side==(depth>width) ? (u&63) : 64+(u&31);
            const auto* lut=light::ramp(warm ? 124 : 112,light::fade(d));
#else
            const auto& faceAxis=f.axis[side];
            const int along=side ? eye.z+shutter.z-north+ray.zAt(d) : eye.x-shutterCenter+ray.xAt(d);
            const int u=(clamp(along-faceAxis.start,faceAxis.width)*faceAxis.rate)>>16;
            const int tex=(faceAxis.mask==63 ? 0 : 64)+(u&faceAxis.mask);
            const auto* lut=light::ink+shade[warm];
#endif
            const unsigned step=table.inverse(limit(768,height));
#ifdef SHOP_LONGPLAY
            const auto* ink=warm ? rackInk : caseInk;
#else
            const auto* ink=f.ink;
#endif
            coverStripe(col.data()+seam,ink,tex,
                unsigned((seam-face)*step+step/2)<<16,step<<16,bottom-seam,lut);
        }
        if (top<seam) {
            const int bit=1<<(warm+2*(plane!=lidY));
            auto* row=workspace::storage.scenery.lids[warm+2*(plane!=lidY)];
            if (!(col.prepared&bit)) { col.prepare(plane,warm,row); col.prepared|=bit; }

#ifdef SHOP_LONGPLAY
            // Keep long, foreground lid spans off the multiboot
            // byte-copy path. Scenery and samples are word aligned.
            int i=top;
            while (i<seam && (i&3)) {
                col.data()[i]=row[i];
                ++i;
            }
            while (i+4<=seam) {
                __builtin_memcpy(col.samples+(i>>2),__builtin_assume_aligned(row+i,4),4);
                i+=4;
            }
            while (i<seam) {
                col.data()[i]=row[i];
                ++i;
            }
#else
            // Nearer cover already fills [seam,80). Every sample
            // preceding top is still zero until farther geometry draws.
            // Only the two boundary words need a mask, even for a lid
            // spanning the whole screen.
            const int first=top>>2,last=(seam-1)>>2;
            auto source=[&](int i) __attribute__((always_inline)) {
                unsigned word;
                __builtin_memcpy(&word,__builtin_assume_aligned(row+4*i,4),4);
                return word;
            };
            const unsigned mask=~0u>>((3-((seam-1)&3))*8);
            const unsigned old=col.samples[last];
            for (int i=first;i<last;++i) col.samples[i]=source(i);
            col.samples[last]=(old&~mask)|(source(last)&mask);
            col.samples[first]&=~0u<<((top&3)*8);
            // Metal rim at the real entry and exit. The long sales run
            // has a center joint fixed to the counter, even in a turn.
            if (id<sizeof(shopArt::caseStyle) && seam-top>=3) {
                const auto* rim=light::ink+shade[2];
                col.data()[top]=rim[warm ? 13 : 9];
                if (face<=bottom) col.data()[seam-1]=rim[warm ? 12 : 8];
                if (id==3 && ((line.joint^nz)>=0)) {
                    const int at=toRow(h,az*unsigned(__builtin_abs(line.joint)));
                    if (at>top && at<seam) col.data()[at]=rim[13];
                }
            }
#endif
        }
#ifndef SHOP_EXPOSURE
        // Each colour ray owns the two pixel centres one native pixel
        // to either side. On an axial view only the lateral inverse
        // depth varies. Re-evaluate the winning exit at both centres.
        int inner=top,outer=top;
        int footIn=bound(foot),footOut=footIn;
        if (!eye.sine || !eye.cosine) {
            const auto& axis=eye.cosine ? line.x : line.z;
            if (h>0) {
                const unsigned along=eye.cosine ? exitZ : exitX;
                const unsigned lateral=eye.cosine ? exitX : exitZ;
                const unsigned step=8*((eye.cosine ? nx : nz)<0 ? axis.minus : axis.plus);
                if (lateral+step>along) {
                    inner=bound(toRow(h,lateral-step<along ? along : lateral-step));
                    outer=bound(toRow(h,lateral+step));
                }
            }
            if (d && side==bool(eye.cosine)) {
                const unsigned step=8*axis.near;
                footIn=bound(toRow(h+640,near-step));
                footOut=bound(toRow(h+640,near+step));
                if (h<=0) {
                    inner=bound(toRow(h,near-step));
                    outer=bound(toRow(h,near+step));
                }
            }
        }
        inner=limit(inner,clipIn);
        outer=limit(outer,clipOut);
        footIn=limit(clipIn,footIn);
        footOut=limit(clipOut,footOut);
        if (!col.count) col.frontFace=hits[j];
        const unsigned jhit=++col.count;
        if (outer!=inner || footIn!=footOut || inner!=top || footIn!=bottom) {
            auto& edge=col.profile[col.split++];
            edge={uint8_t(top),uint8_t(bottom),uint8_t(inner),uint8_t(outer),
                  uint8_t(footIn),uint8_t(footOut),uint8_t(clipIn),uint8_t(clipOut)};
        }
        clipIn=inner;
        clipOut=outer;
        if (d<col.subjectDepth) {
            viewIn=inner;
            viewOut=outer;
        }
        const unsigned left=d|((col.position<0 ? outer : inner)<<16);
        const unsigned right=d|((col.position<0 ? inner : outer)<<16);
        if (jhit<stride) {
            col.hits[jhit]=left;
            col.hits[stride+jhit]=right;
        } else {
            sight[col.column].extra[jhit-stride]=left;
            sight[col.column+1].extra[jhit-stride]=right;
        }
#else
        if (d<col.subjectDepth) col.visible=limit(top,col.visible);
        unsigned packedHit=unsigned(d)|(unsigned(top)<<16);
        if (++col.count<stride) col.hits[col.count]=packedHit;
        else sight[col.column].extra[col.count-stride]=packedHit;
#endif
        if (plane==col.eye.deck+640) col.front=top;
        else if (!col.farFloor) col.farFloor=bottom;
        col.bottom=top;
        end=limit(end,top);
        clip=top;
        // From below a lid the next face on the same raised floor
        // projects wholly behind this one, including its top edge.
        if (eye.y<=plane && plane>lidY) break;
    }
#ifndef SHOP_EXPOSURE
    if (col.visible) {
        col.visible=col.position<0 ? viewOut : viewIn;
        col.visibleRight=col.position<0 ? viewIn : viewOut;
    }
    col.limitY[0]=clipIn;
    col.limitY[1]=clipOut;
#endif
    col.hits[0]|=unsigned(col.count)<<16;
    return end;
}
#undef SALES_CODE
