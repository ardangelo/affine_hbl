struct HeaderBand { int top,end,step; unsigned phase; };
EWRAM_BSS HeaderBand headerBand;
// A high, non-blocking two-sided lightbox. Clip against the actual
// column stop, and sample from the unclipped top when walking under it.
#if defined(SYS_GBA)
__attribute__((section(".iwram3"),target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
static void marquee(Column& col) {
    const bool neon=col.eye.z-north+shutter.z<eastAt(27);
    const int plane=north-shutter.z+(neon ? p12 : -21*256);
    const int sill=neon ? floorY+15*256 : floorY+5*256;
    const int dz=plane-col.eye.z;
    if ((dz^col.ray.dz)<0 || !col.ray.dz) return;
    const int d=(unsigned(__builtin_abs(dz))*col.inverseZ+128)>>8;
    if (d<32 || d>=int(col.hits[0]&65535)) return;
    const int x=col.eye.x+col.ray.xAt(d)-shutterCenter+(neon ? 49 : 9)*256;
    if (unsigned(x)>=8*256) return;
    auto& band=headerBand;
    if (col.eye.sine || !band.step) {
        const int scale=col.scale(d);
        const int first=(col.eye.horizon+(((col.eye.y-sill-(neon ? 1024 : 512))*scale+2048)>>12))>>1;
        const int last=(col.eye.horizon+(((col.eye.y-sill)*scale+2048)>>12))>>1;
        int y=bound(first);
        const int end=bound(last);

        const int step=y>=end ? 1 : table.inverse(limit(768,last-first));
        unsigned v=(y-first)*step+step/2;
        band={y,end,step,v};
    }
    auto [y,end,step,v]=band;
    if (y>=end) return;
    const int u=(dz<0 ? 2047-x : x)>>5;
    if (neon) {
        auto* lut=light::ramp(124,128);
#ifdef SHOP_LONGPLAY
        constexpr int offset=32768+4096;
#else
        constexpr int offset=6144+4;
#ifndef SHOP_EXPOSURE
        lut=col.sides+sizeof(light::sideInk)+(lut-light::ink);
#endif
#endif
        fineStripe(col.data()+y,offset+((u>>1)<<6)+((u&1)<<1),v<<15,unsigned(step)<<15,end-y,lut);
        return;
    }
#ifdef SHOP_LONGPLAY
    const unsigned mask=signBits[u];
    for (;y<end;++y,v+=step)
        col.data()[y]=mask&(1<<limit(v>>12,15)) ? 12 : 1;
#else
    const auto* src=headerAccent+16*u;
    const auto* lut=light::ramp(124,light::fade(d));
#ifndef SHOP_EXPOSURE
    lut=col.sides+sizeof(light::sideInk)+(lut-light::ink);
#endif
    // The common sampler shifts by 26. Shift the Q12 row by 14 to
    // read this sixteen-row column at exactly the same sample centres.
    stripe(col.data()+y,src,v<<14,unsigned(step)<<14,end-y,lut);
#endif
}

// Keep the distant truck and skyline behind the railing at the exit.
// World-space intersections keep their horizontal phase when strafing.
GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((noinline))
static void marketView(Column& col,int stop,int z,int end) {
    const int d=stop+12*256;
    const int u=((z-eastAt(90))*6>>8)&63;
#ifdef SHOP_LONGPLAY
    constexpr int offset=32768+8192;
#else
    constexpr int offset=12288+4;
#endif
    const int scale=col.scale(d);
    const int h=(12*256*scale+4096)>>13;
    const int first=(col.eye.horizon>>1)-((h*34)>>6);
    auto* lut=light::ramp(124,128);
    const int a=bound(first),b=limit(end,bound(first+h));
    if (a<b) {
        const unsigned dv=table.inverse(limit(768,h));
        fineStripe(col.data()+a,offset+((u>>1)<<6)+((u&1)<<1),((a-first)*dv+dv/2)<<16,dv<<16,b-a,lut);
    }
    for (int i=0;i<limit(a,end);++i) col.data()[i]=lut[11];
    for (int i=b;i<end;++i) col.data()[i]=lut[4];
}
