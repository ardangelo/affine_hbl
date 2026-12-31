// A cloth panel uses the same vertical sampling and opaque stop as the
// marquee. Its per-column hem leaves the view through the bend open.
#ifdef SYS_GBA
#define HALL_CODE __attribute__((section(".iwram3"),noinline,target("arm"))) GBA_OPTIMIZE("Os")
#else
#define HALL_CODE
#endif
struct Drape {
    int first,h;
    unsigned dv;
    HALL_CODE void project(Column& col,int d) {
        const int scale=col.scale(d);
        first=(col.eye.horizon+(((col.eye.y-ceilingY)*scale+2048)>>12))>>1;
        h=(1152*scale+4096)>>13;
        dv=h ? table.inverse(limit(768,h)) : 1;
    }
};
struct Drapes {
    struct Drop { int16_t z,left; };
    static constexpr Drop folds[]={{32*256,-9*256},{38*256,0},{45*256,5*256}};
    Drape cache[3];
    int lo=32*256,hi=45*256;
    // A straight view uses one common depth for each panel.
    // Project its longest hanging strip once before testing the rays.
    HALL_CODE void prepare(Column& col,int z) {
        if (col.eye.sine) return;
        lo=32767; hi=-32768;
        for (int i=0;i<3;++i) {
            const int at=folds[i].z;
            const int d=col.eye.cosine<0 ? z-at : at-z;
            if (d<64) continue;
            auto& p=cache[i];
            p.project(col,d);
            if (p.first+p.h<=0 || p.first>=80) continue;
            if (lo>at) lo=at;
            hi=at;
        }
    }
};
HALL_CODE static void awning(Column& col,int x,int z,int wallZ,Drapes& fabric) {
    const auto& eye=col.eye;
    const bool back=wallZ<z;
    const int stop=col.hits[0]&65535;
    for (int i=0;i<3;++i) {
        const int k=back ? i : 2-i;
        const auto& fold=Drapes::folds[k];
        const int dz=fold.z-z;
        if (back ? dz>=0 || fold.z>fabric.hi : dz<=0 || fold.z<fabric.lo) break;
        if (back ? fold.z<=wallZ : fold.z>=wallZ) continue;
        const int d=(__builtin_abs(dz)*col.inverseZ+128)>>8;
        if (d<64 || d>=stop) continue;
        const int u=(x+col.ray.xAt(d)-fold.left)>>6;
        if (unsigned(u)>=64) continue;
        Drape& patch=fabric.cache[k];
        if (eye.sine) patch.project(col,d);
        auto [first,h,dv]=patch;
        const int lo=bound(first),end=bound(first+((hem[u]*h+8)>>4));
        if (end<=lo || h<1) continue;
#ifdef SHOP_EXPOSURE
        static constexpr uint8_t green[]={0,1,2,2,3,10,10,10,10,11,11,11,11,12,12,12};
#else
        static constexpr uint8_t green[]={0,32,34,35,57,57,58,59,60,61,62,63,64,65,66,67};
#endif
#ifdef SHOP_LONGPLAY
        const unsigned cloth=32768+5*2048+(u>>1)*16+(u&1)*2;
        fineStripe(col.data()+lo,cloth,((lo-first)*dv+dv/2)<<14,dv<<14,end-lo,green);
#else
        stripe(col.data()+lo,tarpInk+16*u,((lo-first)*dv+dv/2)<<14,dv<<14,end-lo,green);
#endif
    }
}

// The tops, nosings and risers all use the same fixture level.
// Keep the original distance buckets and grade without multiplying
// and looking up two light tables at every projected edge.
struct TreadShade {
    uint8_t offsets[65]{};
    constexpr TreadShade() {
        for (int i=0;i<=64;++i) offsets[i]=light::grade[(110*light::gain[i]+64)>>7];
    }
    const uint8_t* at(int d) const {
        return light::ink+offsets[limit(64,(d+64)>>7)];
    }
};
constexpr TreadShade treadShade{};

// Travel increases towards the upper landing in 30 cm runs and
// 20 cm rises. Between the first and last noses the tread under
// the camera is opaque too, including rays that cross no nose.
struct Flight {
    int s,level,axis,n;
    int saved=0,last=0,finish=0;
    uint8_t edges[16];
    alignas(4) uint8_t samples[80];
    int coord(int x,int z) const {
        return axis==0 ? z-stairStart : axis==1 ? eastAt(23)+320-z :
               axis==2 ? northAt(53)-x : northAt(88)-x;
    }
    GBA_COLD_CODE GBA_OPTIMIZE("Os") void prepare(int x,int z) {
        axis=z<eastAt(37) ? (x<northAt(57) && z<eastAt(28) ? 1 : 2) :
            (z>eastAt(84) && x<northAt(64) ? 3 : 0);
        n=axis==1 ? 15 : axis==3 ? 10 : 5;
        s=coord(x,z);
        // The aisle alongside P09 shares its eastings with the
        // steps but is already on the upper deck in both directions.
        level=stockCutaway(x,z) ? n : steps(s,n);
    }
};
#ifdef SYS_GBA
__attribute__((section(".iwram3"),noinline,target("arm")))
#ifdef SHOP_LONGPLAY
GBA_OPTIMIZE("Os")
#else
GBA_OPTIMIZE("O2")
#endif
#endif
static int stairs(Column& col,int x,int wallZ,int end,Flight& flight,int scaleAtWall) {
    auto& f=flight;
    const int stop=col.hits[0]&65535;
    int which=f.axis;
    // From the landing the two descents are at right angles.
    if (which==2 && wallZ<eastAt(23)+320 && x<northAt(59)) which=1;
    const int s=which==f.axis ? f.s : eastAt(23)+320-(col.eye.z-north+shutter.z);
    const int n=which==1 ? 15 : f.n;
    const int level=which==f.axis ? f.level : steps(s,n);
    const int there=steps(which==1 ? eastAt(23)+320-wallZ : f.coord(x,wallZ),n);
    // An eastbound ray can reach the stock aisle through the portal.
    // Its distant endpoint says nothing about the width of the stairs.
    // The tread under the eye is part of the flight too. Viewed
    // across the run it can span the entire screen, including rays
    // that end on a side wall without crossing a nose.
    const bool tread=unsigned(level-1)<unsigned(n-1);
    const auto finishTread=[&](int first,int last) __attribute__((always_inline)) {
        if (first>=last) return;
        const int ink=treadShade.at(0)[5+(level&1)];
        while (first<last) col.data()[first++]=ink;
    };
    if (level==there) {
        if (tread) finishTread(end,col.bottom);
        return end;
    }
    if (!which && level>there) {
        const int gap=s-(5*treadRun-96);
        const int d=gap>0 ? (unsigned(gap)*col.inverseZ+128)>>8 : 0;
        if (col.eye.x-shutterCenter+col.ray.xAt(d)>20*256) return end;
    }
    const int delta=which>=2 ? col.ray.dx : col.ray.dz;
    if (!delta) return end;
    const bool axial=which>=2 ? !col.eye.cosine : !col.eye.sine;
    const int sign=level<there ? 1 : -1;
    const int floor=which&1 ? lidY : floorY;
    int bottom=col.front;
    const int wall=col.farFloor ? col.farFloor : col.projectY(floor+there*treadRise,scaleAtWall);
    // A nearer wall can use a prefix of an already projected flight.
    // Cache the reciprocal, direction and last tread reached.
    const int inv=which>=2 ? col.inverseX : col.inverseZ;
    const int key=sign*inv;
    if (which!=f.axis || f.saved!=key || sign*(there-f.finish)>0) {
        int edge=80;
        f.saved=which==f.axis ? key : 0;
        const int finish=f.finish=axial ? (sign>0 ? n : 0) : there;
        unsigned phase=unsigned(__builtin_abs(level*treadRun+sign*96-s))*inv+128;
        // Advance in Q16 to keep exactly the same distance rounding at
        // each nose, even for oblique rays at a doorway.
        for (int i=level;i!=finish;i+=sign,phase+=treadRun*inv) {
            const int d=phase>>8;
            const int scale=col.scale(d);
            const int y=floor+i*treadRise;
            const int near=col.projectY(y,scale);
            if (i==level) edge=f.last=near;
            if (sign<0 && edge<=near) {
                f.edges[i-1]=edge;
                continue;
            }
            const auto* lut=treadShade.at(d);
            if (i!=level) {
                if (edge>near) f.samples[--edge]=lut[10];
                while (edge>near) f.samples[--edge]=lut[5+(i&1)];
            }
            if (sign>0) {
                const int far=col.projectY(y+treadRise,scale);
                while (edge>far) f.samples[--edge]=lut[3];
            }
            f.edges[i+sign]=edge;
        }
    }
    if (tread) finishTread(f.last,bottom);
    bottom=limit(bottom,f.last);
    int k=f.edges[there];
    if (wall<k && there && there!=n) {
        const auto* lut=treadShade.at(stop);
        int at=limit(bottom,k);
        const int color=lut[5+(there&1)];
        while (at>wall) col.data()[--at]=color;
    }
    while (k<bottom && (k&3)) { col.data()[k]=f.samples[k]; ++k; }
    for (;k+4<=bottom;k+=4)
        __builtin_memcpy(col.samples+(k>>2),__builtin_assume_aligned(f.samples+k,4),4);
    for (;k<bottom;++k) col.data()[k]=f.samples[k];
    // The wall must meet the deck at its own depth. The starting
    // deck would clip the bottom off a wall seen across a descent.
    return limit(col.bottom,limit(wall,int(f.edges[there])));
}
#undef HALL_CODE
