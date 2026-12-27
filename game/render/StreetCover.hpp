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
EWRAM_BSS bool nearCar[carCount];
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
#ifdef SHOP_LONGPLAY
    // Keep the compact path's bottom clamp next to its stripe loop.
    int top,end;
#else
    const int end=bound(bottom);
    int top;
    const auto* lut=light::ramp(nearCar[id] ? 112 : 124,light::fade(d));
    if (nearCar[id]) {
        const int y=eye.y-parkingY;
        const int deck=col.projectY(parkingY+hoodHeight,scale);
        if (deck<end) {
            const unsigned step=table.inverse(height);
            const unsigned phase=(deck-bottom+height)*step+step/2;
            stripe(col.data()+deck,carColumn(u),phase<<16,step<<16,end-deck,lut);
        }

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
            top=bound(roof);
            join=limit(deck,col.projectY(parkingY+hoodHeight,gs));
            if (top<join && gh>0) {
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
                const unsigned phase=(top-roof)*step+step/2;
                stripe(col.data()+top,carColumn(face),phase<<16,step<<16,join-top,lut);
            }
            if (y>sedanHeight) {
                const int far=col.projectY(parkingY+sedanHeight,col.scale(exit));
                while (top>far) col.data()[--top]=lut[10];
            }
        } else if (y>hoodHeight) {
            // With no cabin on this ray the deck runs to the far edge.
            back=limit(zExit,d+rayLength(front ? x : b.x1-b.x0-x,ray.dx));
            top=join=col.projectY(parkingY+hoodHeight,col.scale(back));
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
    } else
#endif
    {
        const int first=bottom-height;
        // The two pictures share a cabin. Lower the grazing face toward
        // the deck so that a second sliver of glass cannot stand behind it.
        const int dx=__builtin_abs(ray.dx), dz=__builtin_abs(ray.dz);
        const int drop=side ? (dz-(dx>>1))>>2 : (dx-dz)>>1;
        const int edge=coverTop[u]<drop ? limit(48,drop) : coverTop[u];
        top=bound(first+((edge*height+64)>>7));
#ifdef SHOP_LONGPLAY
        end=bound(bottom);
        const auto* lut=light::ramp(124,light::fade(d));
#endif
        if (top<end) {
            const unsigned step=table.inverse(height);
            const unsigned phase=(top-first)*step+step/2;
            stripe(col.data()+top,carColumn(u),phase<<(10+carBits),step<<(10+carBits),end-top,lut);
        }
    }
    if (top>=end) return;
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;
}
