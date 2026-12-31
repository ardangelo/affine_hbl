// The recess is open at the foot and above the stepped cheek. From the
// landing, downhill rays can leave through either of these openings.
namespace flight {
using namespace kitchen;
#ifndef SHOP_LONGPLAY
// Eight texels per unit, stored bottom first for the normal wall sampler.
// The cheek, rail brackets and tread bands use the same six-texel pitch.
struct Paint {
    uint8_t back[60][64]{}, cheek[60][64]{}, door[24][64]{};
    constexpr Paint() {
        for (int x=0;x<60;++x) for (int y=0;y<64;++y) {
            const int h=limit(x/6+1,8)*3;
            const int r=y-limit(x/2,24);
            int ink=y>52 ? 2 : y>23 ? 5 : 4;
            if (!(y%6) || !(x%12)) --ink;
            if (y==24 || y==25) ink=y==25 ? 6 : 2;
            if (r<3 || (r<=9 && x%12<2)) ink=2;
            if (r>=7 && r<=10) ink=r==7 ? 1 : r==10 ? 15 : 13;
            if (y>=51 && y<=54) ink=y==53 ? 7 : 2;
            // Keep the left-turn marker on the backing wall, above the rail.
            if (x>=2 && x<26 && y>=23 && y<40) {
                const int dy=__builtin_abs(y-31);
                ink=x==2 || x==25 || dy==8 ? 1 : x==3 || x==24 || dy==7 ? 9 : 2;
                if ((x>=5+dy && x<=13 && dy<=6) || (x>=13 && x<=22 && dy<=2)) ink=11;
            }
            back[x][y]=ink;
            const int drop=h-1-y;
            cheek[x][y]=drop==0 ? 7 : drop==1 ? 5 : drop==2 || y<2 ? 1 :
                        x%12<2 ? 4 : 2;
        }
        for (int z=0;z<24;++z) for (int y=0;y<64;++y) {
            const int a=limit(z,23-z);
            int ink=y%6 ? 4 : 3;
            if (y>=24 && y<55 && a>=2) ink=1;
            if (y>=25 && y<=52 && a>=4) ink=a==11 ? 1 : 3;
            if (a>=5 && a<=10 && y>=35 && y<=46)
                ink=y==35 ? 12 : y==46 ? 15 : 14;
            if (y==31 && a>=9) ink=7;
            if (y==56 && a>=5) ink=15;
            door[z][y]=ink;
        }
    }
};
constexpr Paint paint{};
#endif

// Exact division by the tread pitch over the full inset, including
// the last texel before each riser.
constexpr int band(int x) { return limit(8,(x*2731)>>19); }
static_assert([] {
    for (int x=0;x<end;++x)
        if (band(x)!=limit(8,x/pitch)) return false;
    return true;
}());

constexpr auto& entry=workspace::storage.scenery.entrance;

// Paired columns copy the first ray's depth and never read the second
// token. Longplay keeps this scan in the active scenery overlay.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
TURN_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb"),noinline))
#else
__attribute__((always_inline)) inline
#endif
static void entryPlanes(int step) {
    for (int i=0;i<120;i+=step) {
        const int s=stops[i];
        entry[i]=s==corner.z || s==-corner.x ? s : 0;
    }
}

// The kitchen and the sales floor can appear on different rays in one
// view. Their tokens live independently within the geometry scratch union.
constexpr int interior=0x101;
PROJECT_CODE static void prepare(const View& e) {
    // Beyond the back wall, a forward view cannot meet the kitchen.
    if (e.cutRoom || unsigned(e.z-corner.z+24*256)>width+48*256 ||
        (!e.sine && e.cosine>0 && e.z>=corner.z+host.z1-host.z0) ||
        ((e.cutaway&(1u<<slot)) && !e.climbing)) {
        __builtin_memset(entry,0,sizeof(entry));
    } else if (inside(e.x-shutterCenter,e.z+shutter.z-north) || (e.cutaway&(1u<<slot))) {
        __builtin_memset(entry,1,sizeof(entry));
    } else {
        entryPlanes(e.rayEdge==60 ? 2 : 1);
    }
}

// Keep the Thumb painter outside the turn overlay. The cartridge runs it
// directly from ROM and multiboot uses its ordinary code segment.
#ifdef SYS_GBA
#ifdef SHOP_LONGPLAY
GBA_OPTIMIZE("Os")
#else
GBA_OPTIMIZE("O2")
#endif
__attribute__((target("thumb"),noinline,section(".gnu.linkonce.t.kitchen")))
#endif
static bool paintRay(Column& col,int token,unsigned offset) {
    const auto& e=col.eye;
    const auto r=col.ray;
    const int ox=e.x-corner.x, oz=e.z-corner.z;
    const bool inner=token==interior;
    bool cheek=token==corner.z;
    const int wallDepth=col.hits[0]&65535;
    int d=wallDepth;
    int x,z;
    if (inner && unsigned(ox)<end && unsigned(oz)<width) {
        d=0;
        x=ox;
        z=oz;
    } else if (inner) {
        // The eye can also be outside the recess on the approach.
        // Intersect both axes before sampling the interior walls.
        d=0;
        if (ox<0 || ox>=end) {
            if (ox<0 ? r.dx<=0 : r.dx>=0) return false;
            d=rayLength(ox<0 ? -ox : ox-end,r.dx);
        }
        if (oz<0 || oz>=width) {
            if (oz<0 ? r.dz<=0 : r.dz>=0) return false;
            const int side=rayLength(oz<0 ? -oz : oz-width,r.dz);
            if (side>d) {
                d=side;
                cheek=oz<0;
            }
        }
        x=ox+r.xAt(d);
        z=oz+r.zAt(d);
        if (x>=end && ox>=end && !cheek) x=end-1;
        if (z>=width && oz>=width) z=width-1;
        if (ox<0 && x<0) x=0;
        if (cheek) z=0;
        // Beyond the opening the uncut wall continues to the corner.
        if (z>=host.z1-host.z0) return false;
        if ((ox<0 && z>=width) || (cheek && x>=end)) {
            col.hits[0]=d;
            if (d<col.subjectDepth) col.visible=0;
            const int scale=col.scale(d);
            col.face(offset,d,col.projectY(ceilingY,scale),col.projectY(base,scale));
            return true;
        }
    } else {
        x=token<0 ? 0 : ox+r.xAt(d);
        z=cheek ? 0 : oz+r.zAt(d);
    }
    if (d>24*256 || unsigned(x)>=end || unsigned(z)>=width) return false;
#ifdef SHOP_LONGPLAY
    // Reuse both reciprocals from the wall pass for the recess exit.
    const int tx=r.dx ? ((r.dx<0 ? x : end-x)*col.inverseX+128)>>8 : 65535;
    const int tz=r.dz ? ((r.dz<0 ? z : width-z)*col.inverseZ+128)>>8 : 65535;
#else
    const int tx=rayLength(r.dx<0 ? x : end-x,r.dx);
    const int tz=rayLength(r.dz<0 ? z : width-z,r.dz);
#endif
    const int far=d+limit(tx,tz);
    const int u=clamp(ox+r.xAt(far),end);
    const int v=clamp(oz+r.zAt(far),width);
    const int farScale=col.scale(far);
    const bool door=tx<tz && r.dx>0;
    const bool open=tx<tz ? r.dx<0 : r.dz<0;
    const int slope=col.projectY(base+height(u),farScale);
    // The aisle is already projected. Through either open edge an
    // axial ray with the incline below the screen needs no second pass.
    if (open && inner && !e.cosine && !d && slope==80) return false;
    const int nearScale=col.scale(d);
    const int bottom=col.projectY(base,nearScale);
    const auto shade=[&](int depth,[[maybe_unused]] bool side,[[maybe_unused]] int coord) __attribute__((always_inline)) {
#ifdef SHOP_LONGPLAY
        return light::ramp(light::ambient[2],light::fade(depth));
#elif defined(SHOP_EXPOSURE)
        const int level=side ? light::walls[Stock].side[1][((host.z0+coord)>>6)&511]
                             : light::walls[Stock].face[slot][0][((host.x0+coord)>>6)+64];
        return light::ramp(level,light::fade(depth));
#else
        return (side ? col.sides+sizeof(light::ink) : light::ink)+
            stockLight.offset[limit(64,(depth+64)>>7)];
#endif
    };
#ifndef SHOP_LONGPLAY
    const auto panel=[&](const uint8_t* art,int depth,int lo,int hi,const uint8_t* lut) __attribute__((always_inline)) {
        if (lo>=hi) return;
        const unsigned step=unsigned(depth*col.recip)*80;
        const unsigned phase=(unsigned(e.y-base)<<21)-(2*lo+1-e.horizon)*step;
        stripe(col.data()+lo,art,phase,0u-2*step,hi-lo,lut);
    };
#endif
    int y=limit(bottom,slope);
    if (open && inner) {
        // The view downhill continues into the original aisle.
        if (wallDepth<col.subjectDepth) col.visible=0;
        const int scale=col.scale(wallDepth);
        col.face(offset,wallDepth,col.projectY(ceilingY,scale),limit(y,col.projectY(col.base,scale)));
    } else {
        col.hits[0]=far;
        col.visible=far<col.subjectDepth ? 0 : 80;
        const int first=col.projectY(ceilingY,nearScale);
#ifdef SHOP_LONGPLAY
        // Anchor the shutter and arrow to the actual recessed walls.
        // Sampling the outer wall here would slide the sign during a turn.
        col.base=base;
        col.exposure=light::ambient[2];
        const int column=door ? 128+(v>>4) : u>>4;
        col.face(facing(serviceOffset)[column],far,first,y);
#else
        const auto* ink=shade(far,door,door ? v : u);
        const int top=limit(y,col.projectY(base+8*256,farScale));
        for (int j=first;j<top;++j) col.data()[j]=ink[3];
        panel(door ? paint.door[v>>5] : paint.back[u>>5],far,top,y,ink);
#endif
    }
    const int step=limit(8,1+band(x));
    const int last=cheek ? col.projectY(base+step*(pitch/2),nearScale) : bottom;
    if (cheek) {
#ifdef SHOP_LONGPLAY
        col.face(offset,d,last,bottom);
        if (last<bottom) col.data()[last]=shade(d,false,x)[7];
#else
        panel(paint.cheek[x>>5],d,last,bottom,shade(d,false,x));
#endif
    }
    if (y>=last) return true;
    col.surface={uint8_t(y),uint8_t(last)};
    // The ramp meets the aisle at floor level. Traverse fixed world-space
    // bands back to front, reversing their order on the way down.
    const bool uphill=e.sine>0;
    const bool axial=!e.cosine && (uphill || inner);
    if (axial && (col.prepared&1)) {
        col.copyCap(0,y,last);
        return true;
    }
    auto* dst=axial ? col.tread(0) : col.data();
    const int start=y;
    const int stop=axial && uphill ? (ox>=0 ? 80 : col.projectY(base,col.scale(-ox))) : last;
    if (axial) {
        y=uphill ? col.projectY(base+rise,col.scale(end-ox)) : col.projectY(base,col.scale(ox));
        col.prepared|=1;
    }
    const int ix=table.inverse(__builtin_abs(r.dx));
    const int dir=r.dx<0 ? pitch : -pitch;
    int next=axial ? (uphill ? run : 0) : band(u)*pitch+(r.dx<0 ? pitch : 0);
    while (y<stop) {
        const bool partial=!r.dx || (r.dx>0 ? next<=(axial ? 0 : x) : next>=x);
        const int depth=partial ? d : ((__builtin_abs(next-ox)*ix+128)>>8);
        const int line=partial ? stop : limit(stop,col.projectY(base+height(next),col.scale(depth)));
        const auto* lut=shade(depth,false,partial ? x : next);
        const int h=line-y;
        if (h>0) {
            const int dark=(h+2)>>2;
            const int lineInk=lut[6];
            for (;y<line-dark-1;++y) dst[y]=lineInk;
            if (h>=2) dst[y++]=lut[7];
            const int shadeInk=lut[h<2 ? 5 : 2];
            for (;y<line;++y) dst[y]=shadeInk;
        }
        next+=dir;
    }
    if (axial) col.copyCap(0,start,last);
    return true;
}

// During a turn on the stairs, the incline can span all 60 wall rays.
// Reuse a completed stripe on the adjacent pair, including its depth.
// The two rail buffers otherwise sit idle in this room. Axial views
// instead reuse the precise row pattern across the entire width.
PROJECT_CODE static bool draw(Column& col,int token,unsigned offset) {
    if (token!=interior || !col.eye.cosine) return paintRay(col,token,offset);
    if (col.prepared&1) {
        __builtin_memcpy(col.data(),col.tread(1),80);
        col.hits[0]=col.cap[0][0];
        col.visible=col.cap[0][1];
        col.surface=col.cachedSurface;
        col.prepared&=~1u;
        return true;
    }
    if (!paintRay(col,token,offset)) return false;
    __builtin_memcpy(col.tread(1),col.data(),80);
    col.cap[0][0]=col.hits[0];
    col.cap[0][1]=col.visible;
    col.cachedSurface=col.surface;
    col.prepared|=1;
    return true;
}
} // namespace flight
