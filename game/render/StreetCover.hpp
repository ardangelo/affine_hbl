// Included inside the elbow raster. Both faces meet at the same world
// corner. The painted span also clips the runner and guards.
#ifdef SHOP_LONGPLAY
constexpr int carBits=5, carShift=2, carLight=124;
#else
constexpr int carBits=6, carShift=0, carLight=112;
#endif
static_assert(sizeof(coverInk)==((384>>carShift)<<carBits));
inline const uint8_t* carColumn(int u) {
    return coverInk+((u>>carShift)<<carBits);
}
inline int endColumn(int z,bool front,int id) {
    // Exclude mirror overhang from the bumper's width.
    return (front ? 192 : 288)+6+clamp((front ? z : (id ? carWidth : 768)-z)*(id ? 21 : 28)>>8,84);
}
EWRAM_BSS uint16_t carDetail[carCount];
#ifdef SYS_GBA
TURN_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
static void streetCover(Column& col,int plane) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const bool side=plane<0;
    const int d=side ? rayLength(__builtin_abs(-plane-eye.x),ray.dx)
                     : rayLength(__builtin_abs(plane-eye.z),ray.dz);
    if (d<32 || d>=int(col.hits[0]&65535)) return;
    const int z=eye.z+ray.zAt(d)+shutter.z-north;
    const int id=z<streetBays[1].z0-256 ? 0 : z<streetBays[2].z0-256 ? 1 :
                 z<streetBays[3].z0-256 ? 2 : 3;
    const auto& b=streetBays[id];
    const int x=eye.x+ray.xAt(d)-shutterCenter-b.x0;
    const bool front=ray.dx<0;
    const int detail=carDetail[id];
    // Extend the end panel from the visible corner as the car gains
    // depth. An omitted column contributes neither paint nor an actor hit.
    if (side && detail<256) {
        const int along=ray.dz<0 ? b.z1-z : z-b.z0;
        if (along>=detail*(id ? 4 : 3)) return;
    }
    const int u=side ? endColumn(z-b.z0,front,id) : clamp((x*(id ? 5461 : 6144))>>16,192);
    const int scale=(eye.focal*table.scale[limit(1536,(d+4)>>3)])>>8;
    const int bottom=(eye.horizon+(((eye.y-parkingY)*scale+2048)>>12))>>1;
    const int height=(sedanHeight*scale+4096)>>13;
    if (height<=0 || bottom<=0 || height>768) return;
    const int first=bottom-height;
    int top=0;
    if (detail<256) {
        // The main texture covers the entire long face. Its cabin runs
        // from 40 to 135, with a narrow painted deck above the body.
        const bool cabin=!side && unsigned(u-40)<96;
        top=bound(first+(cabin ? 0 : (5*height+8)>>4));
    }
    const int end=bound(bottom);
    int body=top;
    const auto* lut=light::ramp(carLight,light::fade(d));
    if (detail) {
        const auto mix=[detail](int a,int b) { return a+(((b-a)*detail+128)>>8); };
        const int flat=top;
        const int y=eye.y-parkingY;
        const int deck=col.projectY(parkingY+hoodHeight,scale);
        body=deck;
        // Measure from the body hit to the near and far X planes of the
        // cabin. The ray can leave through a door before reaching the glass.
        const int right=b.x1-b.x0-hood;
        const int gap=front ? x-right : trunk-x;
        const int toExit=front ? x-trunk : right-x;
        const int width=b.z1-b.z0;
        const int dz=ray.dz<0 ? z-b.z0 : b.z1-z;
        const int zExit=d+rayLength(dz,ray.dz);
        int back=d;
        if (gap>0) back+=rayLength(gap,ray.dx);
        int join=deck;
        top=deck;
        if (toExit>0 && back<zExit && back<int(col.hits[0]&65535)) {
            const int exit=limit(zExit,d+rayLength(toExit,ray.dx));
            const int gs=gap>0 ? col.scale(back) : scale;
            const int gh=(gs+4)>>3;
            const int roof=(eye.horizon+(((y-sedanHeight)*gs+2048)>>12))>>1;
            const int glass=bound(roof);
            top=y>sedanHeight ? col.projectY(parkingY+sedanHeight,col.scale(exit)) : glass;
            join=limit(deck,col.projectY(parkingY+hoodHeight,gs));
            int window=glass;
            if (detail<256) {
                top=mix(flat,top);
                join=mix(deck,join);
                window=mix(flat,glass);
            }
            if (window<join) {
                // Sample the same straight window band as the flat view.
                // Side glass spans 96 columns and the end glass spans 72.
                int face;
                if (gap>0) {
                    const int v=eye.z+ray.zAt(back)+shutter.z-north-b.z0;
                    face=(front ? 192 : 288)+12+clamp((front ? v : width-v)*(id ? 18 : 24)>>8,72);
                } else {
                    face=40+clamp(((x-trunk)*(id ? 24 : 32))>>8,96);
                }
                const unsigned step=table.inverse(gh);
                const unsigned phase=(glass-roof)*step+step/2;
                stripe(col.data()+window,carColumn(face),phase<<(10+carBits),step<<(10+carBits),join-window,lut);
            }
            while (window>top) col.data()[--window]=lut[10];
        } else {
            if (y>hoodHeight) {
                // With no cabin on this ray the deck runs to the far edge.
                back=limit(zExit,d+rayLength(front ? x : b.x1-b.x0-x,ray.dx));
                top=col.projectY(parkingY+hoodHeight,col.scale(back));
            }
            if (detail<256) top=mix(flat,top);
            join=top;
        }
        if (join<deck) {
            // Carry the stamped fender ridges along the car, across both decks.
            const int step=(ray.zAt(back-d)*table.inverse(deck-join))>>8;
            int v=((z-b.z0)*256)+(step>>1);
            for (int i=deck-1;i>=join;--i,v+=step) {
                const int edge=limit(v,(width<<8)-v);
                col.data()[i]=lut[edge<112*256 ? 10 : 9];
            }
            if (deck-join>2 && join!=top) col.data()[join]=lut[8];
        }
    }
    if (body<end) {
        const unsigned step=table.inverse(height);
        const unsigned phase=(body-first)*step+step/2;
        stripe(col.data()+body,carColumn(u),phase<<(10+carBits),step<<(10+carBits),end-body,lut);
    }
    if (top>=end) return;
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;
}
