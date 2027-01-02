// First shop. All distances are Q8 in the sales-floor chart. Only appearance
// changes inside these windows. The solid host owns shots and actor clipping.
#ifndef SHOP_LONGPLAY
namespace shopArt {
#if defined(SYS_GBA) && defined(PRELIT_COLUMNS)
#define SHOP_INK TURN_CODE __attribute__((noinline,target("arm"))) GBA_OPTIMIZE("Os")
#elif defined(SYS_GBA)
#define SHOP_INK TURN_CODE __attribute__((noinline,target("thumb"))) GBA_OPTIMIZE("Os")
#else
#define SHOP_INK
#endif
static_assert(sizeof(elevations)/sizeof(*elevations)==21);
static_assert(sizeof(shopArtCases)==4*96*64);
using namespace shopFixtures;
static_assert(panels()[shops].x0==0 && panels()[shops].z1-panels()[shops].z0==3*3072);
static_assert(shops<32 && sizeof(caseStyle)==shops);
static_assert(sizeof(shopArtLightbox)==64*16);
static_assert(sizeof(shopArtRooms)==128*64 && sizeof(shopArtReturn)==32*64);

struct Mapping {
    struct Axis { int start, span, scale, pitch; };
    Axis axis[boxCount][2]{};
    // Across X then along Z. Each normal owns its own ordered run of bays.
    uint8_t face[boxCount][2][2][8]{};
    constexpr Mapping() {
        for (int i=0;i<boxCount;++i) {
            const auto& b=panels()[i];
            for (int side=0;side<2;++side) {
                const int a=side ? b.z0 : b.x0;
                const int w=(side ? b.z1 : b.x1)-a;
                const int n=(w+1536)/3072;
                axis[i][side]={a,w,((n ? n : 1)*(256<<16)+w/2)/w,w/(n ? n : 1)};
            }
        }
        for (const auto& run:runs)
            for (int bay=0;bay<8;++bay)
                face[run.host][run.side][run.reverse][bay]=run.bays[bay];
    }
};
constexpr Mapping mapping{};

// Only the shop side of the connecting walls uses the detailed finishes.
constexpr bool hasFinish(unsigned host,bool side,int wallZ) {
    return (host>=shops && host<=lastShop) || (host==westSouth && wallZ<p07) ||
           (host>=baySouth && host<=bayNorth) || (host==neonSouth && !side) || host==landingWest;
}
constexpr int slot(int id) {
    constexpr int count=lastShop-shops+1;
    return id<=lastShop ? id-shops : id==westSouth ? count :
           id<=landingWest ? count+1+id-neonSouth : count+3+id-baySouth;
}
static_assert([] {
    for (const auto& run:runs) {
        const auto& axis=mapping.axis[run.host][run.side];
        if (axis.span<=0 || ((axis.span-1)*axis.scale>>24)>=8) return false;
    }
    return true;
}(), "Shop bay index outside the authored run");

// Clip a fixed-height column to the aperture or the visible part of a mount.
// Retain the unclipped phase at the head. The scale used by the wall raster
// saturates below 32 ticks, so a 6-unit display can exceed the small table.
__attribute__((always_inline)) inline int row(const Column& c,int y,int scale) {
    return (c.eye.horizon+(((c.eye.y-y)*scale+2048)>>12))>>1;
}
__attribute__((always_inline)) inline void paint(Column& c,const uint8_t* src,int a,int b,int lo,int hi,const uint8_t* lut,int shift=16) {
    if (lo<a) lo=a;
    if (hi>b) hi=b;
    if (lo>=hi) return;
    unsigned dv=b-a<=768 ? table.inverse(b-a) : fixedRatioQ16(1,b-a);
    // A short sign stores 16 rows. Do not let a rounded reciprocal
    // cross the final row when its projected height exceeds 256.
    if (shift==14 && dv*(b-a)>65536) --dv;
    stripe(c.data()+lo,src,((lo-a)*dv+dv/2)<<shift,dv<<shift,hi-lo,lut);
}

// One shallow DVD window. Trace through the sill to a fixed rear plane.
// The jamb naturally covers it at grazing angles. No view-bank switches.
#ifdef SYS_GBA
#define WINDOW_CODE __attribute__((section(".iwram3.shop"),noinline,target("thumb"))) GBA_OPTIMIZE("Os")
#else
#define WINDOW_CODE
#endif
WINDOW_CODE static void recess(Column& c,int local,int d,int start,int foot,
                            int end,const uint8_t* lut) {
    constexpr int width=96*24, depth=384;
    const int a=local-16*24;
    constexpr int sill=floorY+224, lintel=sill+1392;
    int lo=bound(start),hi=limit(end,bound(foot));
    if (lo>=hi) return;
    const int side=((c.ray.dz>0 ? width-a : a)*c.inverseZ+128)>>8;
    const int rear=(depth*c.inverseX+128)>>8;
    const bool cheek=c.ray.dz && side<rear;
    const int run=cheek ? side : rear;
    const int scale=c.scale(d+run);
    const int top=row(c,lintel,scale),bottom=row(c,sill,scale);
    const uint8_t* src;
    if (cheek) {
        src=shopArtReturn+64*clamp((__builtin_abs(c.ray.xAt(run))*85)>>10,32);
    } else {
        const int u=clamp(((a+c.ray.zAt(run))*3641)>>16,128);
        src=shopArtRooms+(127-u)*64;
    }
    if (lo==start) c.data()[lo++]=lut[1];
    if (hi==foot && hi>lo) c.data()[--hi]=lut[4];
    while (lo<hi && lo<top) c.data()[lo++]=lut[2];
    while (hi>lo && hi>bottom) c.data()[--hi]=lut[4];
    paint(c,src,top,bottom,lo,hi,lut);
}

// One decision per visible bay. A moving resolution strip or a change
// of aim must never cut a second finish into the same piece of furniture.
// Only consecutive appearances keep the 3/4-unit distance dead band.
EWRAM_BSS unsigned epoch;
EWRAM_BSS unsigned history[slot(bayNorth)+1][2][8];
constexpr int detail(int n,int t,int old) {
    const int range=n+(t>>1);
    // At a glancing angle each column covers more stock. Keep the last
    // angle between thresholds, independent of jumps in paired-ray count.
    if (t>2*n+(old==3 ? -192 : old<0 ? 0 : 192) && t>1024) return 3;
    const int span=t>n ? range+(t-n) : range;
    if (span<7*256+(old==0 ? 192 : old<0 ? 0 : -192)) return 0;
    if (span<19*256+(old<0 ? 0 : old<2 ? 192 : -192)) return 1;
    return 2;
}
static_assert(detail(7*256,0,0)==0 && detail(7*256,0,1)==1);
static_assert(detail(960,1920,2)==1 && detail(960,1920,3)==3);

PROJECT_CODE static unsigned selectBay(const View& eye,int id,bool side,bool reverse,int bay,unsigned& entry) {
    const auto& b=panels()[id];
    const int x=eye.x-shutterCenter,z=eye.z+shutter.z-north;
    const auto& axis=mapping.axis[id][side];
    const int center=axis.start+bay*axis.pitch+axis.pitch/2;
    const int n=__builtin_abs(side ? x-(reverse ? b.x0 : b.x1) : z-(reverse ? b.z1 : b.z0));
    const int t=__builtin_abs((side ? z : x)-center);
    const int old=(entry&~3u)==epoch-4 && entry ? int(entry&3) : -1;
    entry=epoch|detail(n,t,old);
    return entry&3;
}

// Neighbouring rays normally hit the same face. Resolve its ROM
// descriptors once for each continuous run, retaining the bay LOD.
struct Run {
    int key;
    Elevation surface;
};
EWRAM_BSS Run last;
struct Levels {
    uint8_t offset[2][65]{};
    constexpr Levels() {
        for (int j=0;j<2;++j)
            for (int i=0;i<=64;++i)
                offset[j][i]=light::grade[((j ? 105 : 121)*light::gain[i]+64)>>7];
    }
};
constexpr Levels levels{};
#ifdef SHOP_EXPOSURE
EWRAM_BSS uint8_t visible[120];
#else
struct Interval { int first; unsigned width; };
EWRAM_BSS Interval mount;
#endif
SHOP_INK static void finish(Column& c,int id,bool side,int along,int d,int first,int end) {
    if (first>=end) return;
    const auto& axis=mapping.axis[id][side];
    const int local=clamp(along-axis.start,axis.span);
    const int fixed=local*axis.scale;

    const bool reverse=side ? c.ray.dx>0 : c.ray.dz<0;
    const int bay=fixed>>24;
    const int key=(id<<5)|(int(side)<<4)|(int(reverse)<<3)|bay;
    const bool window=key==((shops<<5)|(1<<4)|(1<<3));
    if (last.key!=key) {
        auto& entry=history[slot(id)][side][bay];
        const unsigned mip=(entry&~3u)==epoch ? entry&3 : selectBay(c.eye,id,side,reverse,bay,entry);
        const unsigned face=mapping.face[id][side][reverse][bay];
#ifdef PRELIT_COLUMNS
        const unsigned offset=face*(sizeof(light::ink)/16*mipBytes)+512-(512>>mip);
        last={key,{shelves+offset,mip+1}};
#else
        last={key,elevations[face][mip]};
#endif
    }
    const auto& elevation=last.surface;
    const int center=(reverse ? ~fixed : fixed)&0xffffff;
    const int shift=16+elevation.shift;
    const int x=center>>shift;
#ifdef PRELIT_COLUMNS
    constexpr int pitch=2; // One ROM index per column.
#else
    constexpr int pitch=128;
#endif
    const auto* src=elevation.column+x*pitch;
    const auto* lut=light::ink+levels.offset[side][limit(64,(d+64)>>7)];
    int step=(d*c.recip)>>8;
#ifndef SHOP_EXPOSURE
    // Sample horizontal courses from the projected plane. The rail
    // height, unlike the stock texture, never follows the rounded ray.
    // Exclude jambs, the window and the vanishing point.
    if (c.returnGap && !window && d<6144) {
        const unsigned p=__builtin_abs(c.position);
        if (p>=12) step=(102u*c.returnGap*table.inverse(p)+32768)>>16;
    }
#endif
    const int t=(ceilingY-c.eye.y+c.base-floorY)*102+(2*first+1-c.eye.horizon)*step;
    if (window && unsigned((center>>16)-32)<192) {
        const int scale=c.scale(d);
        const int start=row(c,floorY+1616,scale), foot=row(c,floorY+224,scale);
        const int head=limit(end,start);
        const int sill=bound(foot);
        if (head>first) wallStripe(c.data()+first,src,unsigned(t)<<14,unsigned(step)<<15,head-first,lut);
        if (sill<end) wallStripe(c.data()+sill,src,unsigned(t+(sill-first)*2*step)<<14,
                                 unsigned(step)<<15,end-sill,lut);
        recess(c,local,d,start,foot,end,lut);
    }
    else wallStripe(c.data()+first,src,unsigned(t)<<14,unsigned(step)<<15,end-first,lut);
}

// The only projecting sign marks the DVD window. Keep its host depth
// and clip against the other fixtures. Nothing projects over rear cover.
struct Mount { int16_t x0,x1,z0,z1,y0,y1; };
constexpr Mount sign={-1088,0,eastAt(35),eastAt(35)+128,floorY+1280,floorY+1568};
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
// At most one sign per frame. Keep its setup out of the hot overlay.
GBA_COLD_CODE __attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#else
SALES_CODE
#endif
static void prepare(Projector& view,int x,int z) {
#ifndef SHOP_EXPOSURE
    mount={0,0};
#endif
    last.key=-1;
    epoch+=4;
    if (!epoch) {
        __builtin_memset(history,0,sizeof(history));
        epoch=4;
    }
    const auto& eye=view.eye;
#ifdef SHOP_EXPOSURE
    if (x>=0) return;
#endif
    if (z>p07 || (eye.cutaway&(1u<<shops))) return;
    const auto& m=sign;
    const int l=m.x0-x,r=m.x1-x,a=m.z0-z,b=m.z1-z;
    const int far=(((eye.sine>0 ? r : l)*eye.sine+(eye.cosine>0 ? b : a)*eye.cosine)>>12)+48;
    if (far<=48 || far>42*256 || (m.y0-eye.y)*eye.focal>far*(eye.horizon+2)) return;
    if ((!eye.sine && (eye.cosine>0 ? b<=0 : a>=0)) ||
        (!eye.cosine && (eye.sine>0 ? r<=0 : l>=0))) return;
    const bool sx=l>0 || r<0, sz=a>0 || b<0;
    if (!sx && !sz) return;
    const Point p={l>0 ? l : r,a>0 ? b : a};
    const Point q={l>0 ? r : l,a>0 ? a : b};
    const bool left=(l>0)==(a>0);
    Point low=left ? p : q,high=left ? q : p;
    if (!sx) {
        low={a>0 ? l : r,a>0 ? a : b};
        high={a>0 ? r : l,a>0 ? a : b};
    } else if (!sz) {
        low={l>0 ? l : r,l>0 ? b : a};
        high={l>0 ? l : r,l>0 ? a : b};
    }
#ifdef SHOP_EXPOSURE
    int lo=0,hi=120;
#else
    int lo=0,hi=240;
#endif
    if (!view.clip(low,lo,hi) || !view.clip({-high.x,-high.z},lo,hi)) return;
#ifdef SHOP_EXPOSURE
    for (int j=lo;j<hi;j+=(eye.rayEdge==60 ? 2 : 1)) visible[j]=1;
#else
    mount={sampleEdge(lo),unsigned(sampleEdge(hi)-sampleEdge(lo))};
#endif
}

WINDOW_CODE static void mounts(Column& c,int x,int z,int stop) {
    const auto ray=c.ray;
    const auto& m=sign;
    auto at=[](int gap,int inv) { return (gap*inv+128)>>8; };
    const int ax=ray.dx<0 ? x-m.x1 : m.x0-x;
    const int az=ray.dz<0 ? z-m.z1 : m.z0-z;
    const int dx=at(ax,c.inverseX),dz=at(az,c.inverseZ);
    const bool side=dx>dz;
    const int d=side ? dx : dz;
    if (d<48 || d>=stop) return;
    const int exit=limit(ray.dx ? at(ax+m.x1-m.x0,c.inverseX) : 65535,
                         ray.dz ? at(az+m.z1-m.z0,c.inverseZ) : 65535);
    if (exit<=d) return;
    const int front=c.scale(d);
    const int start=row(c,m.y1,front),bottom=row(c,m.y0,front);
    const int rear=c.scale(exit);
    const int lo=bound(limit(start,row(c,m.y1,rear)));
    const int high=row(c,m.y0,rear);
    const int hi=limit(c.bottom,bound(bottom>high ? bottom : high));
    if (lo>=hi) return;
    const auto* lut=light::ramp(114,light::fade(d));
    int a=lo,b=hi;
    while (a<b && a<start) c.data()[a++]=lut[4];
    while (a<b && b>bottom) c.data()[--b]=lut[8];
    if (side) {
        while (a<b) c.data()[a++]=lut[3];
    } else {
        const int u=clamp(((x+ray.xAt(d)-m.x0)*61)>>10,64);
        paint(c,shopArtLightbox+16*(ray.dz<0 ? 63-u : u),start,bottom,a,b,lut,14);
    }
}
#undef WINDOW_CODE
#undef SHOP_INK
}
#endif
