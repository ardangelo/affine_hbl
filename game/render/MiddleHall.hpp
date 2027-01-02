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
#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
    // One call per backdrop. Keep the inner per-ray awning in IWRAM.
    GBA_COLD_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#else
    HALL_CODE
#endif
    void prepare(Column& col,int z) {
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
#undef HALL_CODE
