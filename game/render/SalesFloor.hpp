// Store each projected face in its opening column. The raster unlinks
// it at the far edge. IDs remain stable for cover, cutaways and shots.
constexpr int boxCount=panelCount;
static_assert(2*boxCount<255);
#ifdef SYS_GBA
#define SALES_CODE __attribute__((section(".iwram6"),noinline,target("thumb"))) GBA_OPTIMIZE("Os")
#else
#define SALES_CODE
#endif
struct FaceSpan {
    uint16_t offset;
    uint8_t end,next;
};
EWRAM_BSS FaceSpan distances[1+2*boxCount];
// Only the nearest X and Z planes can win the opaque depth test.
// Compare perpendicular offsets once, before applying the ray reciprocals.
inline auto& opaque=workspace::storage.scenery.opaque;
SALES_CODE static void projectBoxes(const View& eye,int inv) {
    Projector view{eye,inv,{},{}};
    view.init();
    const int x=eye.x-shutterCenter,z=eye.z+shutter.z-north;
    const int stride=eye.rayEdge==60 ? 2 : 1;
    for (int i=0;i<120;i+=stride) {
        sight[i].extra[0]=0;
        opaque[0][i]=opaque[1][i]=~0u;
    }
    // Each angular interval is an exact test on quantized display rays.
    // Rays crossing either portal must fit through its two jambs.
    struct Interval { int lo=0,hi=120; };
    Interval west,hall,east;
    auto gate=[&](Interval& opening,int at,int l,int r) {
        const bool back=z>at;
        if (z!=at && (!view.clip({(back?r:l)-x,at-z},opening.lo,opening.hi) ||
             !view.clip({x-(back?l:r),z-at},opening.lo,opening.hi))) opening.hi=0;
    };
    int gx=(x+40*256)>>11,gz=(z+40*256)>>11;
    const uint8_t* mask=nullptr;
    const bool chute=z<eastAt(27) && x<p08;
    const bool foyer=x<northAt(55) && z<eastAt(36);
    const bool corridor=x<northAt(61) && z>=eastAt(85);
    if (foyer) hall.hi=east.hi=0;
    if (!foyer && !eye.cutaway && !eye.extraCut[0] && !eye.extraCut[1] && x<=20*256 && z<p09) {
        if (unsigned(gx)<12 && unsigned(gz)<21)
            mask=level::cameraPath::viewMask+9*level::cameraPath::viewOffsets[gz*12+gx];
        if (z<p07) gate(hall,p07,-2432,-128);
        west=east=hall;
        if (z>p07) gate(west,p07,-2432,-128);
        else west={};
        if (z<p09) {
            if (z<panels()[24].z0) gate(east,panels()[24].z0,2560,5120);
            gate(east,p09,2688,4992);
        } else east={};
    }
    if (!corridor && z>=p09 && !eye.cutaway && !eye.extraCut[0] && !eye.extraCut[1]) {
        if (unsigned(gx)<12 && unsigned(gz)<21)
            mask=level::cameraPath::viewMask+9*level::cameraPath::viewOffsets[gz*12+gx];
        gate(hall,p09,2688,4992);
        west=hall;
        gate(west,p07,-2432,-128);
    }
    // Neither end of the route sees around two blind corners.
    for (int i=chute ? 30 : corridor ? 40 : 0;i<boxCount;++i) {
        if (foyer && i==16) i=30;
        if (foyer && i==31) i=69;
        if (corridor && i==46) i=80;
        if (i==0 && west.lo>=west.hi) i=16;
        // The walls forming a doorway face the viewer *outside*
        // the aperture. Only fixtures beyond those walls are clipped.
        if (i==18 && hall.lo>=hall.hi) i=24;
        if (i==27 && hall.lo>=hall.hi) i=30;
        if (i==34 && east.lo>=east.hi) i=69;
        if (i==69 && (z>p07 || (!eye.sine && (eye.cosine>0 ? z>eastAt(36) : z<rearEdge)))) i=80;
        if (i==80 && z<p09) break;
        if (mask && i<69 && !(mask[i>>3]&(1u<<(i&7)))) continue;
        if ((i<32 ? eye.cutaway : eye.extraCut[i/32-1])&(1u<<(i&31))) continue;
        Interval range=i<16 ? west : i>=69 ? Interval{} : i>=34 ? east :
            ((i>=18 && i<24) || (i>=27 && i<30)) ? hall : Interval{};
        const auto& b=panels()[i];
        if (mask && i>=18 && i<30 && z<p07) {
            const int l=-128-x;
            if ((b.x0-x)*(panels()[17].z1-z)>l*((l>=0 ? b.z1 : b.z0)-z)) continue;
        }
        if (i>=34 && i<69 && mask && z<panels()[24].z0) {
            const int right=4992-x;
            if ((b.x0-x)*(p09-z)>right*((right>0 ? b.z1 : b.z0)-z)) continue;
            const int corner=2560-x;
            if ((b.x1-x)*(panels()[24].z0-z)<corner*((corner>0 ? b.z0 : b.z1)-z))
                continue;
        }
        const int l=b.x0-x,r=b.x1-x,a=b.z0-z,c=b.z1-z;
        if ((!eye.sine && (eye.cosine>0 ? c<=0 : a>=0)) ||
            (!eye.cosine && (eye.sine>0 ? r<=0 : l>=0))) continue;
        auto add=[&](int lo,int hi,bool side) {
            if (lo>=hi) return;
            unsigned key=1+2*i+int(side);
            auto& first=sight[lo].extra[0];
            int plane=side ? (l>0 ? l : r<0 ? -r : 0) : (a>0 ? a : c<0 ? -c : 0);
            if (!lowPanel(i)) {
                const unsigned material=i==75 || i==76 ? 2 : i==72 || i==80 ? 4 :
                                        i==69 || i==71 ? 6 : !!(fixture(i)&12);
                const unsigned code=unsigned(plane)*8+material;
                auto* row=opaque[side];
                const int step=eye.rayEdge==60 ? 2 : 1;
                for (int j=lo;j<hi;j+=step)
                    if (row[j]>code) row[j]=code;
                return;
            }
            distances[key]={uint16_t(plane),uint8_t(hi),uint8_t(first)};
            first=key;
        };
        // The two facing sides share a corner. Clip the silhouette
        // once, then split at that corner. Ties belong to one side.
        const bool sx=l>0 || r<0, sz=a>0 || c<0;
        if (sx || sz) {
            const Point near={l>0 ? l : r,a>0 ? a : c};
            const Point along={near.x,a>0 ? c : a};
            const Point front={l>0 ? r : l,near.z};
            const bool sideFirst=(l>0)==(a>0);
            Point low=sideFirst ? along : front, high=sideFirst ? front : along;
            if (!sx) {
                low={a>0 ? l : r,near.z};
                high={a>0 ? r : l,near.z};
            } else if (!sz) {
                low={near.x,l>0 ? c : a};
                high={near.x,l>0 ? a : c};
            }
            int lo=range.lo,hi=range.hi;
            if (!view.clip(low,lo,hi) || !view.clip({-high.x,-high.z},lo,hi)) continue;
            auto edge=[&](int k) { return k+((k&1) && paired(k-1,eye.rayEdge)); };
            lo=edge(lo);
            hi=edge(hi);
            if (sx && sz) {
                int mid=lo,h=hi;
                if (!view.clip(near,mid,h)) mid=hi;
                mid=edge(mid);
                add(lo,mid,sideFirst);
                add(mid,hi,!sideFirst);
            } else add(lo,hi,sx);
        }
        // The camera may pass over a counter. Its lid still begins
        // below the screen and ends at the real exit point on each ray.
        if (l<=0 && r>=0 && a<=0 && c>=0 && lowPanel(i))
            add(0,120,false);
    }
}

#ifdef SHOP_LONGPLAY
TURN_CODE __attribute__((noinline)) void coverStripe(uint8_t* dst,const uint8_t* ink,int u,
        unsigned v,unsigned dv,int count,const uint8_t* lut) {
    const auto* src=ink+((u>>2)<<5);
    if (u&2) sampleRows<27,1>(dst,src,v,dv,count,lut);
    else sampleRows<27,0>(dst,src,v,dv,count,lut);
}
#else
inline void coverStripe(uint8_t* dst,const uint8_t* ink,int u,unsigned v,unsigned dv,
                        int count,const uint8_t* lut) {
    stripe(dst,ink+(u<<6),v,dv,count,lut);
}
#endif

// The broader face carries the front artwork even when it runs along Z.
// Divide long runs into whole bays instead of stretching a single display.
struct FaceScale {
    int16_t x,z;
    constexpr static int rate(int width,bool front) {
        int bays=front ? (width+768)/1536 : 1;
        return ((front ? 64 : 32)*(bays ? bays : 1)<<16)/width;
    }
};
struct Kit {
    FaceScale face[boxCount]{};
    constexpr Kit() {
        for (int i=0;i<boxCount;++i) {
            if (!lowPanel(i)) continue;
            const auto& b=panels()[i];
            int x=b.x1-b.x0,z=b.z1-b.z0;
            face[i]={int16_t(FaceScale::rate(x,x>=z)),int16_t(FaceScale::rate(z,z>x))};
        }
    }
};
constexpr Kit kit{};
struct Hit { uint16_t d; uint8_t id; bool side; };

#ifdef SYS_GBA
__attribute__((section(".iwram3"),noinline,target("arm")))
GBA_OPTIMIZE("O2")
#endif
static int paintBoxes(Column& col,const Hit* hits,int count,int end) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
    int clip=80;
    for (int j=0;j<count && clip;++j) {
        const auto [d,id,side]=hits[j];

        const auto& b=panels()[id];
        const bool warm=fixture(id)&2;
        const int plane=lid(id);
        const int width=b.x1-b.x0,depth=b.z1-b.z0;
        const int x=clamp(eye.x-shutterCenter+ray.xAt(d)-b.x0,width);
        const int z=clamp(eye.z+shutter.z-north+ray.zAt(d)-b.z0,depth);
        const int scale=col.scale(d);
        const int face=(eye.horizon+(((eye.y-plane)*scale+2048)>>12))>>1;
        const int height=(640*scale+4096)>>13;
        const int bottom=limit(clip,bound(face+height));
        const int top=eye.y>plane ? col.projectY(plane,col.scale(d+col.boxRun(x,z,width,depth))) : bound(face);
        if (top>=bottom) continue;
        const int seam=limit(bottom,bound(face));
        if (seam<bottom) {
            const auto& f=kit.face[id];
            const int u=(side ? z*f.z : x*f.x)>>16;
            const int tex=side==(depth>width) ? (u&63) : 64+(u&31);
            const auto* lut=light::ramp(warm ? 124 : 112,light::fade(d));
            const unsigned step=table.inverse(limit(768,height));
            coverStripe(col.data()+seam,warm ? rackInk : caseInk,tex,
                unsigned((seam-face)*step+step/2)<<16,step<<16,bottom-seam,lut);
        }
        if (top<seam) {
            const int bit=1<<(warm+2*(plane!=lidY));
            auto* row=workspace::storage.scenery.lids[warm+2*(plane!=lidY)];
            if (!(col.prepared&bit)) { col.prepare(plane,warm,row); col.prepared|=bit; }

            // Keep long, foreground lid spans off the multiboot
            // byte-copy path. Scenery and samples are word aligned.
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
        }
        if (d<col.subjectDepth) col.visible=limit(top,col.visible);
        unsigned packedHit=unsigned(d)|(unsigned(top)<<16);
        if (++col.count<stride) col.hits[col.count]=packedHit;
        else sight[col.column].extra[col.count-stride]=packedHit;
        if (plane==col.eye.deck+640) col.front=top;
        else if (!col.farFloor) col.farFloor=bottom;
        col.bottom=top;
        end=limit(end,top);
        clip=top;
        // From below a lid the next face on the same raised floor
        // projects wholly behind this one, including its top edge.
        if (eye.y<=plane && plane>lidY) break;
    }
    col.hits[0]|=unsigned(col.count)<<16;
    return end;
}
#undef SALES_CODE
