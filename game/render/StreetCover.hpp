// Included inside the elbow raster. Both faces meet at the same world
// corner. The painted span also clips the runner and guards.
#ifdef SHOP_LONGPLAY
constexpr int carBits=4, carShift=3;
#else
constexpr int carBits=6, carShift=0;
#endif
static_assert(sizeof(coverInk)==((384>>carShift)<<carBits) && sizeof(coverTop)==384);
inline const uint8_t* carColumn(int u) {
    return coverInk+((u>>carShift)<<carBits);
}
inline int endColumn(int z,bool front,int id) {
    // Exclude mirror overhang from the bumper's width.
    return (front ? 192 : 288)+6+clamp((front ? z : (id ? carWidth : 768)-z)*(id ? 21 : 28)>>8,84);
}
#ifndef SHOP_LONGPLAY
EWRAM_BSS uint16_t carDetail[carCount];
#endif
#ifdef SHOP_LONGPLAY
PROJECT_CODE
#elif defined(SYS_GBA)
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
    const int u=side ? endColumn(z-b.z0,front,id) : clamp((x*(id ? 5461 : 6144))>>16,192);
    const int scale=(eye.focal*table.scale[limit(1536,(d+4)>>3)])>>8;
    const int bottom=(eye.horizon+(((eye.y-parkingY)*scale+2048)>>12))>>1;
    const int height=(sedanHeight*scale+4096)>>13;
    if (height<=0 || bottom<=0 || height>768) return;
    const int first=bottom-height;
    int top=0;
#ifndef SHOP_LONGPLAY
    const int detail=carDetail[id];
    if (detail<256)
#endif
    {
        // The two pictures share a cabin. Lower the grazing face toward
        // the deck so that a second sliver of glass cannot stand behind it.
        const int dx=__builtin_abs(ray.dx), dz=__builtin_abs(ray.dz);
        const int drop=side ? (dz-(dx>>1))>>2 : (dx-dz)>>1;
        const int edge=coverTop[u]<drop ? limit(48,drop) : coverTop[u];
        top=bound(first+((edge*height+64)>>7));
    }
    const int end=bound(bottom);
    int body=top;
#ifdef SHOP_LONGPLAY
    const auto* lut=light::ramp(124,light::fade(d));
#else
    const auto* lut=light::ramp(124-((detail*12)>>8),light::fade(d));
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
        int painted=deck;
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
            int sill=join;
            // Move both edges of the roof and the glass/deck seam.
            // Reveal the inset glass from the roof down, keeping the
            // original pillar paint below it until the sill catches up.
            if (detail<256) {
                top=mix(flat,top);
                join=mix(deck,join);
                window=mix(flat,glass);
                sill=limit(join,mix(flat,join));
                painted=sill;
            }
            if (window<sill) {
                // Crop to the glazed part of the existing views. The body
                // sheet includes sloped pillars outside the rectangular cabin.
                int face;
                if (gap>0) {
                    const int v=eye.z+ray.zAt(back)+shutter.z-north-b.z0;
                    face=(front ? 192 : 288)+23+clamp((front ? v : width-v)*(id ? 13 : 17)>>8,51);
                } else {
                    face=62+clamp(((x-trunk)*(id ? 14 : 19))>>8,56);
                }
                const unsigned step=table.inverse(gh);
                const unsigned phase=(glass-roof)*step+step/2;
                stripe(col.data()+window,carColumn(face),phase<<16,step<<16,sill-window,lut);
            }
            while (window>top) col.data()[--window]=lut[10];
        } else {
            if (y>hoodHeight) {
                // With no cabin on this ray the deck runs to the far edge.
                back=limit(zExit,d+rayLength(front ? x : b.x1-b.x0-x,ray.dx));
                top=col.projectY(parkingY+hoodHeight,col.scale(back));
            }
            if (detail<256) {
                const int edge=top;
                top=mix(flat,edge);
                painted=top;
                join=top>edge ? top : edge;
            } else join=top;
        }
        // A ray missing the cabin may still cross the sloped pillar
        // on the flat view. Its remaining paint ends at the deck too.
        if (painted<join) {
            const unsigned step=table.inverse(height);
            const unsigned phase=(painted-first)*step+step/2;
            stripe(col.data()+painted,carColumn(u),phase<<16,step<<16,join-painted,lut);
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
#endif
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
