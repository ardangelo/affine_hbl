// Included inside the elbow raster. One visible low face per ray owns
// both the painted span and the occlusion edge for the runner and guards.
#ifdef SHOP_LONGPLAY
#ifdef SYS_GBA
// The linker points the samplers at one contiguous sheet. BG3 ends
// partway through it and the screen base 30 upload supplies the rest.
namespace coverSource=generated::assets::walls;
extern "C" const uint8_t coverInk[sizeof(coverSource::coverInk)];
extern "C" const uint8_t counterTop[sizeof(coverSource::counterTop)];
static_assert([] {
    constexpr unsigned offset=60864, split=sizeof(generated::assets::tiles)-offset;
    for (unsigned i=0;i<sizeof(coverInk);++i) {
        const auto byte=i<split ? generated::assets::tiles[offset+i] : generated::assets::tilemap[i-split];
        if (byte!=coverSource::coverInk[i]) return false;
    }
    for (unsigned i=0;i<sizeof(counterTop);++i)
        if (generated::assets::tilemap[sizeof(coverInk)-split+i]!=coverSource::counterTop[i]) return false;
    return true;
}());
#endif
static_assert(sizeof(coverInk)==(480/4/2)*32);
// The reduced sheet keeps one of every four source columns. Select
// the nibble once and sample its 32 rows with a normalized Q32 phase.
TURN_CODE __attribute__((noinline)) void coverStripe(uint8_t* dst,int u,unsigned v,
                                                    unsigned dv,int count,const uint8_t* lut) {
    const auto* src=coverInk+((u>>3)<<5);
    if (u&4) sampleRows<27,1>(dst,src,v,dv,count,lut);
    else sampleRows<27,0>(dst,src,v,dv,count,lut);
}
#else
static_assert(sizeof(coverInk)==480*64);
inline void coverStripe(uint8_t* dst,int u,unsigned v,unsigned dv,int count,const uint8_t* lut) {
    stripe(dst,coverInk+(u<<6),v,dv,count,lut);
}
#endif

#ifdef SHOP_LONGPLAY
constexpr int topSize=16;
static_assert(sizeof(counterTop)*2==topSize*topSize);
#else
constexpr int topSize=32;
static_assert(sizeof(counterTop)==topSize*topSize);
#endif
#ifdef SYS_GBA
#ifdef SHOP_LONGPLAY
TURN_CODE
#endif
__attribute__((noinline)) GBA_OPTIMIZE("O2")
#endif
static void paintProduce(uint8_t* dst,int top,int seam,const uint8_t* grades,
                         int baseU,int baseV,int du,int dv,const uint16_t* scale) {
    int i=top;
    do {
        const int inv=*scale;
        scale+=4;
        const int u=(baseU+inv*du)>>16;
        const int v=(baseV+inv*dv)>>16;
        int ink=7;
        if (unsigned(u|v)<topSize) {
#ifdef SHOP_LONGPLAY
            const int pair=counterTop[v*(topSize/2)+(u>>1)];
            ink=(pair>>((u&1)*4))&15;
#else
            ink=counterTop[v*topSize+u];
#endif
        }
        dst[i]=light::ink[(grades[i]<<4)+ink];
    } while (++i<seam);
}

// The two bins share one flat cap. Project the exit as well as the
// entry so the end remains solid when looking along a short face.
PROJECT_CODE static int paintCounter(Column& col,int d,bool side,const uint8_t* lut) {
    constexpr auto& b=produce;
    constexpr int width=b.x1-b.x0, depth=b.z1-b.z0, lip=counterY+counterHeight;
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const int x=eye.x+ray.xAt(d)-shutterCenter-b.x0;
    const int z=eye.z+ray.zAt(d)+shutter.z-north-b.z0;
    const int scale=col.scale(d);
    const int face=(eye.horizon+(((eye.y-lip)*scale+2048)>>12))>>1;
    const int seam=bound(face);
    const int height=(counterHeight*scale+4096)>>13;
    const int bottom=bound(face+height);
    if (bottom<=0) return 80;
    if (seam<bottom) {
        const int u=side ? 448+clamp((z*((32<<16)/depth))>>16,32)
                         : 384+clamp((x*((64<<16)/width))>>16,64);
        const unsigned step=table.inverse(limit(768,height));
        const unsigned phase=(seam-face)*step+step/2;
        coverStripe(col.data()+seam,u,phase<<16,step<<16,bottom-seam,lut);
    }
    if (eye.y<=lip) return seam;
    const int run=limit(rayLength(ray.dx<0 ? x : width-x,ray.dx),
                        rayLength(ray.dz<0 ? z : depth-z,ray.dz));
    const int top=col.projectY(lip,col.scale(d+run));
    if (top>=seam) return seam;
    // Intersect each doubled row with the lip plane. The same world
    // position always samples the same fruit, even looking down the end.
    const int rise=((eye.y-lip)*eye.focal+128)>>8;
    // Normalize the ray once. Row reciprocals and UV origins are Q16.
    constexpr int sx=(topSize<<16)/width, sz=(topSize<<16)/depth;
    const int baseU=(eye.x-shutterCenter-b.x0)*sx;
    const int baseV=(b.z1-eye.z+north-shutter.z)*sz;
    const int du=((rise*ray.dx>>4)*sx)>>12, dv=((rise*ray.dz>>4)*sz)>>12;
    if (!col.prepared) col.prepare(lip,12);
    // The visible cap starts at or below the horizon. Rows zero and
    // one already have zero reciprocals, including an odd horizon.
    const auto* inv=table.scale+2*(2*top+1-eye.horizon);
    paintProduce(col.data(),top,seam,col.tread(0),baseU,baseV,du,-dv,inv);
    return top;
}
inline int endColumn(int z,bool front,int id) {
    // Exclude mirror overhang from the bumper's width.
    return (front ? 192 : 288)+6+clamp((front ? z : (id ? carWidth : 768)-z)*(id ? 21 : 28)>>8,84);
}
EWRAM_BSS uint16_t carDetail[carCount];
__attribute__((always_inline)) inline int paintSedan(Column& col,int d,bool side,int id,
                                                    const uint8_t* lut,const uint8_t* cap) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const int z=eye.z+ray.zAt(d)+shutter.z-north;
    const auto& b=streetBays[id];
    const int x=eye.x+ray.xAt(d)-shutterCenter-b.x0;
    const bool front=ray.dx<0;
    const int detail=carDetail[id];
    // Extend the end panel from the visible corner as the car gains
    // depth. An omitted column contributes neither paint nor an actor hit.
    if (side && detail<256) {
        const int along=ray.dz<0 ? b.z1-z : z-b.z0;
        if (along>=detail*(id ? 4 : 3)) return 80;
    }
    const int u=side ? endColumn(z-b.z0,front,id) : clamp((x*(id ? 5461 : 6144))>>16,192);
    const int scale=(eye.focal*table.scale[limit(1536,(d+4)>>3)])>>8;
    const int bottom=(eye.horizon+(((eye.y-parkingY)*scale+2048)>>12))>>1;
    const int height=(sedanHeight*scale+4096)>>13;
    if (height<=0 || bottom<=0 || height>768) return 80;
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
                coverStripe(col.data()+window,face,phase<<16,step<<16,join-window,lut);
            }
            while (window>top) col.data()[--window]=cap[10];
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
                col.data()[i]=cap[edge<112*256 ? 10 : 9];
            }
            if (deck-join>2 && join!=top) col.data()[join]=cap[8];
        }
    }
    if (body<end) {
        const unsigned step=table.inverse(height);
        const unsigned phase=(body-first)*step+step/2;
        coverStripe(col.data()+body,u,phase<<16,step<<16,end-body,lut);
    }
    return top>=end ? 80 : top;
}

#ifdef SYS_GBA
TURN_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
static void streetCover(Column& col,int token) {
    const int plane=token&~slotMask;
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const bool side=plane<0;
    const int d=side ? rayLength(__builtin_abs(-plane-eye.x),ray.dx)
                     : rayLength(__builtin_abs(plane-eye.z),ray.dz);
    if (d<32 || d>=int(col.hits[0]&65535)) return;
    const int id=token&slotMask;
    // Sample the aisle at the world hit, then shade the upright surface
    // like its wall orientation. Horizontal spans keep the overhead light.
    const int z=(side ? eye.z+ray.zAt(d) : plane)+shutter.z-north;
    const int fade=light::fade(d);
    const auto* cap=light::ramp(light::aisles[bank==Street].levels[(z>>8)&127],fade);
#ifdef SHOP_EXPOSURE
    const int x=eye.x+ray.xAt(d)-shutterCenter;
#ifdef SHOP_LONGPLAY
    const int level=side ? light::walls[bank].side[ray.dx>0][(z>>8)&127]
                         : light::facets[bank].face[id][ray.dz<0][((x>>8)+16)&31];
#else
    const int level=side ? light::walls[bank].side[ray.dx>0][(z>>6)&511]
                         : light::walls[bank].face[id][ray.dz<0][((x>>6)+64)&127];
#endif
    const auto* lut=light::ramp(level,fade);
#else
    const auto* lut=side ? col.sides+(ray.dx>0)*sizeof(light::ink)+(cap-light::ink) : cap;
#endif
    const int top=bank==Hall ? paintCounter(col,d,side,lut) : paintSedan(col,d,side,id,lut,cap);
    if (top>=80) return;
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;
}
