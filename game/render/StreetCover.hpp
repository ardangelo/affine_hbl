// Publish each visible low face at its own depth. A distant case can
// project above the fruit stand on the same ray.
#ifdef SHOP_LONGPLAY
#ifdef SYS_GBA
// The linker points the samplers at one contiguous sheet. BG3 ends
// partway through it and the screen base 30 upload supplies the rest.
namespace coverSource=generated::assets::walls;
extern "C" const uint8_t coverInk[sizeof(coverSource::coverInk)];
extern "C" const uint8_t counterTop[sizeof(coverSource::counterTop)];
extern "C" const uint8_t deliveryTop[sizeof(coverSource::deliveryTop)];
static_assert([] {
    constexpr unsigned offset=60864, split=sizeof(generated::assets::tiles)-offset;
    for (unsigned i=0;i<sizeof(deliveryTop);++i)
        if (generated::assets::tilemap[38*64+i]!=coverSource::deliveryTop[i]) return false;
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
// Convert from the shared sampler's U space to a packed column pair.
constexpr int pairOffset(int u) { return (u>>3)<<5; }
TURN_CODE __attribute__((noinline)) void coverStripe(uint8_t* dst,const uint8_t* ink,int u,unsigned v,
                                                    unsigned dv,int count,const uint8_t* lut) {
    const auto* src=ink+pairOffset(u);
    if (u&4) sampleRows<27,1>(dst,src,v,dv,count,lut);
    else sampleRows<27,0>(dst,src,v,dv,count,lut);
}
#else
static_assert(sizeof(coverInk)==480*64);
inline void coverStripe(uint8_t* dst,const uint8_t* ink,int u,unsigned v,unsigned dv,int count,const uint8_t* lut) {
    stripe(dst,ink+(u<<6),v,dv,count,lut);
}
#endif

#ifdef SHOP_LONGPLAY
constexpr int topSize=16, coverOffset=384*4;
static_assert(sizeof(counterTop)*2==topSize*topSize);
#else
constexpr int topSize=32, coverOffset=384*64;
static_assert(sizeof(counterTop)==topSize*topSize);
#endif
#ifdef SYS_GBA
#define HALL_CODE __attribute__((section(".iwram3")))
#define STREET_CODE __attribute__((section(".iwram4")))
HALL_CODE __attribute__((noinline)) GBA_OPTIMIZE("Os")
#endif
static void paintBoxTop(uint8_t* dst,int top,int seam,const uint8_t* grades,const uint8_t* texture,
                         int baseU,int baseV,int du,int dv,const uint16_t* scale) {
    int i=top;
#ifdef SHOP_LONGPLAY
    const auto* src=texture;
    const uint8_t* const shades=light::ink;
#endif
    do {
        const int inv=*scale;
        scale+=4;
        const int u=(baseU+inv*du)>>16;
        const int v=(baseV+inv*dv)>>16;
        int ink=7;
        if (unsigned(u|v)<topSize) {
#ifdef SHOP_LONGPLAY
            const int pair=src[v*(topSize/2)+(u>>1)];
            ink=(pair>>((u&1)*4))&15;
#else
            ink=texture[v*topSize+u];
#endif
        }
#ifdef SHOP_LONGPLAY
        const int value=shades[(grades[i]<<4)+ink];
        dst[i]=value;
        if (i+1<seam) dst[i+1]=value;
        ++i;
        scale+=4;
#else
        dst[i]=light::ink[(grades[i]<<4)+ink];
#endif
    } while (++i<seam);
}

// A face must keep its own lighting when another box hides its base.
__attribute__((always_inline)) inline const uint8_t* faceInk(const Column& col,int id,bool side,
        int x,int z,int fade,const uint8_t* cap) {
    const auto ray=col.ray;
#ifdef SHOP_EXPOSURE
    (void)cap;
#ifdef SHOP_LONGPLAY
    const int level=side ? light::walls[bank].side[ray.dx>0][(z>>8)&127]
                         : light::facets[bank].face[id][ray.dz<0][clamp((x>>8)+13,26)];
#else
    const int level=side ? light::walls[bank].side[ray.dx>0][(z>>6)&511]
                         : light::walls[bank].face[id][ray.dz<0][((x>>6)+64)&127];
#endif
    return light::ramp(level,fade);
#else
    (void)id;
    (void)x;
    (void)z;
    (void)fade;
    return side ? col.sides+(ray.dx>0)*sizeof(light::ink)+(cap-light::ink) : cap;
#endif
}

// The two large source sheets use the same fourth-width sampler as
// produce after normalizing their U coordinates to the reduced sheets.
#ifdef SHOP_LONGPLAY
constexpr int displayFront=64;
static_assert(pairOffset(displayFront+displayFront/2-1)+32==sizeof(deliveryInk));
static_assert([] {
    for (int x=0;x<192;++x) {
        const int u=x*displayFront/128;
        if (pairOffset(u)/32*2+((u>>2)&1)!=x/8) return false;
    }
    return true;
}());
#else
constexpr int displayFront=128;
static_assert((displayFront+displayFront/2)*64==sizeof(deliveryInk));
#endif
static_assert(sizeof(iceInk)==sizeof(deliveryInk) && sizeof(iceTop)==sizeof(deliveryTop));

struct Box {
    const uint8_t *upright,*lid;
    int16_t x0,z0,width,depth,lip,height;
    int16_t front,sx,sz,tx,tz;
    constexpr Box(const level::cameraPath::Partition& p,int h,int w,
                  const uint8_t* ink,const uint8_t* top):
        upright(ink),lid(top),x0(shutterCenter+p.x0),z0(north-shutter.z+p.z0),
        width(p.x1-p.x0),depth(p.z1-p.z0),lip(groundAt(p.z0)+h),height(h),
        front(w),sx((w<<16)/width),sz((w<<15)/depth),
        tx((topSize<<16)/width),tz((topSize<<16)/depth) {}
};
constexpr Box hallBox(int slot,int w,const uint8_t* ink,const uint8_t* top) {
    return {level::cameraPath::market[slot],level::cameraPath::marketHeights[slot],w,ink,top};
}
constexpr Box boxes[]={
    hallBox(counterSlot,64,coverInk+coverOffset,counterTop),
    hallBox(deliverySlot,displayFront,deliveryInk,deliveryTop),
    hallBox(iceSlot,displayFront,iceInk,iceTop),
#ifdef SHOP_LONGPLAY
    {partitions[5],level::cameraPath::partitionsHeights[5],displayFront,iceInk,iceTop},
    {partitions[6],level::cameraPath::partitionsHeights[6],displayFront,deliveryInk,deliveryTop}
#else
    {partitions[5],level::cameraPath::partitionsHeights[5],64,caseInk,iceTop},
    {partitions[6],level::cameraPath::partitionsHeights[6],64,rackInk,deliveryTop}
#endif
};
inline const Box& fixture(int k) { return boxes[bank==Stock ? k+3 : k]; }

// On a straight approach the front and back depths are constant.
// Bake the clipped stripe once instead of reprojecting it on each ray.
struct Face {
    int d,face,height,step,top,fade;
};
EWRAM_BSS Face axial[3];

#ifdef SYS_GBA
HALL_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#else
PROJECT_CODE
#endif
static void projectBoxes(const View& eye,int inv,int z,unsigned low) {
    const int sign=eye.cosine<0 ? -1 : 1;
    const int x=eye.x-shutterCenter;
    Straight p{inv,0,120,eye.rayEdge};
    for (int i=sign<0 ? 0 : partitionCount-1;unsigned(i)<partitionCount;i-=sign) {
        if (!(low&(1u<<i))) continue;
        const auto& b=panels()[i];
        const int near=sign<0 ? z-b.z1 : b.z0-z;
        const int far=sign<0 ? z-b.z0 : b.z1-z;
        if (far<=0) continue;
        const int left=sign<0 ? x-b.x1 : b.x0-x;
        const int right=sign<0 ? x-b.x0 : b.x1-x;
        const int lo=p.edge(left,near,0),hi=p.edge(right,near,1);
        if (left>0) boxSpan(p.edge(left,far,0),lo,(-eye.x-sign*left)|i);
        if (right<0) boxSpan(hi,p.edge(right,far,1),(-eye.x-sign*right)|i);
        if (near<=0 || lo>=hi) continue;
        boxSpan(lo,hi,(eye.z+sign*near)|i);
        const int k=bank==Stock ? i-5 : lidIndex(i);
        const auto& box=fixture(k);
        const int scale=(eye.focal*table.scale[near<32 ? 4 : limit(1536,(near+4)>>3)])>>8;
        const int back=(eye.focal*table.scale[limit(1536,(far+4)>>3)])>>8;
        const int h=eye.y-box.lip;
        const int face=(eye.horizon+((h*scale+2048)>>12))>>1;
        const int height=(box.height*scale+4096)>>13;
        axial[k]={near,face,height,table.inverse(limit(768,height)),
                  bound((eye.horizon+((h*back+2048)>>12))>>1),light::fade(near)};
    }
}

#ifdef SYS_GBA
HALL_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
// Paint the nearest lips first. Shorten the wall only where the
// continuous painted interval actually covers its bottom edge.
static int paintBoxes(Column& col,int token,int column,int end,int first,unsigned wall) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
    unsigned pending=farFaces[column];
    int clip=80;
    do {
        const int slot=token&slotMask;
        const int k=bank==Stock ? slot-5 : lidIndex(slot);
        const auto& b=fixture(k);
        const int plane=token&~slotMask;
        const bool side=plane<0;
        const bool straight=!side && !eye.sine;
        const auto& cache=axial[k];
        const int d=straight ? cache.d : col.faceDepth(plane);
        if (d>=int(col.hits[0]&65535)) break;
        // The near end may graze the eye below the screen while the
        // distant case is still visible. Always trace the exit.
        const int x=eye.x+ray.xAt(d)-b.x0;
        const int z=eye.z+ray.zAt(d)-b.z0;
        int top,face,height,step;
        if (straight && unsigned(x+ray.xAt(b.depth))<unsigned(b.width)) {
            face=cache.face;
            height=cache.height;
            top=eye.y>b.lip ? cache.top : bound(face);
            step=cache.step;
        } else {
            const int scale=col.scale(d);
            face=(eye.horizon+(((eye.y-b.lip)*scale+2048)>>12))>>1;
            height=(b.height*scale+4096)>>13;
            top=eye.y>b.lip ? col.projectY(b.lip,col.scale(d+col.boxRun(x,z,b.width,b.depth))) : bound(face);
            step=table.inverse(limit(768,height));
        }
        const int bottom=limit(clip,bound(face+height));
        if (top<bottom) {
            const int seam=limit(bottom,bound(face));
            if (seam<bottom) {
                const int u=side ? b.front+clamp((z*b.sz)>>16,b.front/2) : clamp((x*b.sx)>>16,b.front);
                const int hitZ=(side ? b.z0+z : plane)+shutter.z-north;
                const int fade=straight ? cache.fade : light::fade(d);
                const auto* cap=light::ramp(light::aisles[0].levels[(hitZ>>8)&127],fade);
                const auto* lut=faceInk(col,slot,side,x+b.x0-shutterCenter,hitZ,fade,cap);
                const unsigned phase=unsigned(seam-face)*step+step/2;
                coverStripe(col.data()+seam,b.upright,u,phase<<16,unsigned(step)<<16,bottom-seam,lut);
            }
            if (top<seam) {
                if (!(col.prepared&(2u<<k))) col.prepare(b.lip,k);
                if (bank==Stock) {
                    // Solid enamel and glass tops have the same light across a
                    // scanline. Their projected clip still follows each ray.
                    const auto* row=workspace::storage.scenery.lids[k];
#ifndef SHOP_LONGPLAY
                    __builtin_memcpy(col.data()+top,row+top,seam-top);
#else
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
#endif
                } else {
                    const int rise=((eye.y-b.lip)*eye.focal+128)>>8;
                    const int du=((rise*ray.dx>>4)*b.tx)>>12, dv=((rise*ray.dz>>4)*b.tz)>>12;
                    const auto* inv=table.scale+2*(2*top+1-eye.horizon);
                    paintBoxTop(col.data(),top,seam,workspace::storage.scenery.lids[k],b.lid,
                        (eye.x-b.x0)*b.tx,(b.z0+b.depth-eye.z)*b.tz,du,-dv,inv);
                }
            }
            if (d<col.subjectDepth) col.visible=limit(top,col.visible);
            col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
            col.hits[0]+=1u<<16;
            // Raised boxes can leave an exposed strip below the face.
            if (bottom<end) col.face(wall,col.hits[0]&65535,first>bottom ? first : bottom,end);
            if (top<end) end=top;
            clip=top;
        }
        token=int16_t(pending);
        pending>>=16;
    } while (token && clip>0);
    return end;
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
    const int hoodHeight=carDeck(id), sedanHeight=hoodHeight+cabinRise;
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
        // The wall walk has already looked up both exact reciprocals.
        const auto runX=[&](int len) __attribute__((always_inline)) {
            return ray.dx ? (len*col.inverseX+128)>>8 : 65535;
        };
        const int zExit=d+(ray.dz ? (dz*col.inverseZ+128)>>8 : 65535);
        int back=d;
        if (gap>0) back+=runX(gap);
        int join=deck;
        top=deck;
        if (toExit>0 && back<zExit && back<int(col.hits[0]&65535)) {
            const int exit=limit(zExit,d+runX(toExit));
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
                coverStripe(col.data()+window,coverInk,face,phase<<16,step<<16,join-window,lut);
            }
            while (window>top) col.data()[--window]=cap[10];
        } else {
            if (y>hoodHeight) {
                // With no cabin on this ray the deck runs to the far edge.
                back=limit(zExit,d+runX(front ? x : b.x1-b.x0-x));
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
        coverStripe(col.data()+body,coverInk,u,phase<<16,step<<16,end-body,lut);
    }
    return top>=end ? 80 : top;
}

#ifdef SYS_GBA
STREET_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
static void streetCover(Column& col,int token) {
    const int plane=token&~slotMask;
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const bool side=plane<0;
    const int d=col.faceDepth(plane);
    if (d>=int(col.hits[0]&65535) || d<32) return;
    const int id=token&slotMask;
    // Sample the aisle at the world hit, then shade the upright surface
    // like its wall orientation. Horizontal spans keep the overhead light.
    const int z=(side ? eye.z+ray.zAt(d) : plane)+shutter.z-north;
    const int fade=light::fade(d);
    const auto* cap=light::ramp(light::aisles[bank==Street].levels[(z>>8)&127],fade);
    const auto* lut=faceInk(col,id,side,eye.x+ray.xAt(d)-shutterCenter,z,fade,cap);
    const int top=paintSedan(col,d,side,id,lut,cap);
    if (top>=80) return;
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;

}
