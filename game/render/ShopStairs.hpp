// Private to ElbowRaster. One Flight caches the camera's position and
// reusable projected edges for the current sweep. Exposure paints one
// profile per ray. Spectrum also records an outer half in Column::step
// for splitWall, which consumes it before the next ray reuses samples.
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
#ifndef SHOP_EXPOSURE
    struct Nose { int tread,riser; };
    Nose nose[16];
    int lined=-1;
    // In a view across the steps each edge is a line through
    // the horizon. Both halves use the same signed Q14 gradient.
#ifdef SYS_GBA
    GBA_COLD_CODE __attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
    void prepareSlopes(const Column& c,int which,int at,int count,int level) {
        const int floor=which&1 ? lidY : floorY;
        lined=which;
        for (int i=0;i<count;++i) {
            const int run=__builtin_abs(i*treadRun+96-at);
            const int u=run<32 ? 16*table.inverse(run<8 ? 8 : run) :
                table.scale[limit(1536,(run+4)>>3)];
            const int h=c.eye.y-floor-i*treadRise;
            const int step=h*u>>6,rise=(h-treadRise)*u>>6;
            nose[i]={i<level ? rise : step,rise};
        }
    }
#endif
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
#ifndef SHOP_EXPOSURE
// Reuse this profile on all rays parallel to the stair run.
// Oblique rays use the same loop with their own end depth.
#ifdef SYS_GBA
__attribute__((section(".iwram3.stairs"),target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
static void stairs(Flight& f,Column& col,int which,
        int s,int level,int n,int there,bool axial) {
    const int floor=which&1 ? lidY : floorY;
    const int sign=level<there ? 1 : -1;
    const int inv=which>=2 ? col.inverseX : col.inverseZ;
    int edge=80;
    f.saved=which==f.axis ? sign*inv : 0;
    const int finish=f.finish=axial ? (sign>0 ? n : 0) : there;
    int run=__builtin_abs(level*treadRun+sign*96-s);
    unsigned phase=unsigned(run)*inv+128;
    // Advance in Q16 to keep exactly the same distance rounding at
    // each nose, even for oblique rays at a doorway.
    for (int i=level;i!=finish;i+=sign,phase+=treadRun*inv) {
        const int d=phase>>8;
        const int scale=col.scale(d);
        const int y=floor+i*treadRise;
        const int near=col.projectY(y,scale);
        if (i==level) {
            edge=f.last=near;
            if (unsigned(level-1)<unsigned(n-1)) {
                const int ink=treadShade.at(0)[5+(level&1)];
                for (int j=edge;j<80;++j) f.samples[j]=ink;
                f.last=80;
            }
        }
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

#endif

#ifdef SYS_GBA
#ifdef SHOP_EXPOSURE
__attribute__((section(".iwram3"),noinline,target("arm")))
#else
__attribute__((section(".iwram3.stairs"),noinline,target("arm")))
#endif
GBA_OPTIMIZE("Os")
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
#ifdef SHOP_EXPOSURE
    // The compact page samples one stair profile per visibility ray.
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
#else
    const int travel=which==1 ? eastAt(23)+320-wallZ : f.coord(x,wallZ);
    const bool axial=which>=2 ? !col.eye.cosine : !col.eye.sine;
    const int delta=which>=2 ? col.ray.dx : col.ray.dz;
    const int floor=which&1 ? lidY : floorY;
    const int inv=which>=2 ? col.inverseX : col.inverseZ;
    // An eastbound ray can reach the stock aisle through the portal.
    // Its distant endpoint says nothing about the width of the stairs.
    if (!which && level && travel<level*treadRun-96) {
        const int gap=s-(5*treadRun-96);
        const int d=gap>0 ? (unsigned(gap)*inv+128)>>8 : 0;
        if (col.eye.x-shutterCenter+col.ray.xAt(d)>20*256) return end;
    }
    const bool tread=unsigned(level-1)<unsigned(n-1);
    const bool across=which>=2 ? !col.eye.sine : !col.eye.cosine;
    const bool forward=which ? delta<0 : delta>0;
    if (across && !tread && forward==bool(level)) return end;
    const int gap=col.returnGap;
    // The inner sample reaches farther on the axis of the flight.
    // Across a flight the run instead grows with screen displacement.
    const int px=__builtin_abs(col.position);
    const bool pair=(axial && gap) || across;
    const int slope=gap ? table.scale[(gap+4)>>3] : 0;
    int inner=end;
    for (int half=0;;++half) {
        const int u=px+(half ? 1 : -1);
        int t=travel;
        if (pair && (axial || !gap)) {
            const int d=axial ? ((gap*table.inverse(u)+128)>>8)*col.eye.focal>>8
                              : (unsigned(stop)*u*table.inverse(col.eye.focal))>>16;
            t=s+(forward ? d : -d);
        }
        const int there=steps(t,n);
        const int projection=slope ? (u*slope+128)>>8 : scaleAtWall;
        const int clip=col.split ? col.limitY[half] : col.bottom;

        const bool crossed=level!=there && delta;
        if (!tread && !crossed && (axial || gap) && !half) return end;
        const int sign=level<there ? 1 : -1;
        if (across) {
            if (f.lined!=which) f.prepareSlopes(col,which,s,n,level);
            const int offset=col.eye.horizon*16384+8192;
            // Once the inner ray reaches the landing, so does the
            // outer. Positive gradients only steepen on the outside.
            // The limiting slope is at one of the two end noses.
            if (!half && !gap && !col.split && crossed && (there==0 || there==n)) {
                const int lastSlope=there ? f.nose[n-1].riser :
                    limit(f.nose[0].tread,f.nose[level-1].tread);
                if (((u*lastSlope+offset)>>15)>=clip)
                    return limit(clip,col.farFloor ? col.farFloor :
                        col.projectY(floor+there*treadRise,projection));
            }
            int edge=clip,lip=clip;
            auto* data=half ? f.samples : col.data();
            int run=__builtin_abs(level*treadRun+sign*96-s);
            unsigned phase=unsigned(run)*inv+128;
            for (int i=level;i!=there;i+=sign,phase+=treadRun*inv) {
                const auto& nose=f.nose[sign>0 ? i : i-1];
                const int top=u*nose.riser+offset;
                const int dy=nose.riser>16384 ? 2*nose.riser : 32768;
                if (((top-dy)>>15)>=edge) {
                    lip=edge;
                    continue;
                }
                const int near=bound((u*nose.tread+offset)>>15);
                const auto* lut=treadShade.at(phase>>8);
                if (edge>near) {
                    const int stop=near>lip ? near : lip;
                    while (edge>stop) data[--edge]=lut[10];
                    const int color=i==level ? (tread ? treadShade.at(0)[5+(level&1)] : 0) :
                        lut[5+(i&1)];
                    if (color || half) while (edge>near) data[--edge]=color;
                    edge=near;
                }
                if (sign>0) {
                    const int far=bound(top>>15);
                    const int color=lut[3];
                    while (edge>far) data[--edge]=color;
                    if (!edge) break;
                }
                // Carry the projected nose into the next run. On a
                // steep line light the rows crossed by one column.
                // A lip below the viewport must not mark the bottom.
                lip=(top-dy)>>15;
            }
            const int wall=col.farFloor ? col.farFloor : col.projectY(floor+there*treadRise,projection);
            if (edge>wall) {
                const auto* lut=treadShade.at(crossed ? stop : 0);
                const int color=there && there!=n ? lut[5+(there&1)] : 0;
                if (color) while (edge>lip && edge>wall) data[--edge]=lut[10];
                if (color || half) while (edge>wall) data[--edge]=color;
                edge=wall;
            }
            if (!half) { inner=edge; continue; }
            f.saved=0; // The cross section reused the axial sample buffer.
            col.step={edge,clip,-1,f.samples};
            return inner;
        }
        if (crossed && (which!=f.axis || f.saved!=sign*inv || sign*(there-f.finish)>0))
            stairs(f,col,which,s,level,n,there,axial);
        // A cut through a tread exposes its remaining run up to the
        // wall. A landing instead leaves the affine floor visible.
        const int wall=crossed ? (col.farFloor ? col.farFloor :
            col.projectY(floor+there*treadRise,projection)) : col.projectY(col.eye.deck,projection);
        const int bottom=crossed ? col.front : clip;
        const int edge=crossed ? f.edges[there] : bottom;
        const int first=limit(clip,limit(wall,edge));
        const int last=crossed ? limit(bottom,f.last) : bottom;
        int join=limit(edge,last);
        int color=0;
        if (wall<join && there && there!=n) {
            color=treadShade.at(crossed ? stop : 0)[5+(there&1)];
            // The bright outer row of a nose continues right up to
            // the wall even when that wall cuts the rest of its run.
            if (axial && crossed && edge==join && f.edges[there+sign]<edge) --join;
        }
        if (half) {
            // The outer wall is always nearer. The shared axial
            // profile below its cut is already correct in both halves.
            col.step={first,join,color,nullptr};
            return inner;
        }
        auto* data=col.data();
        if (color) for (int k=wall;k<join;++k) data[k]=color;
        int k=join;
        while (k<last && (k&3)) { data[k]=f.samples[k]; ++k; }
        for (;k+4<=last;k+=4)
            __builtin_memcpy(__builtin_assume_aligned(data+k,4),__builtin_assume_aligned(f.samples+k,4),4);
        for (;k<last;++k) data[k]=f.samples[k];
        if (!pair) return crossed ? first : end;
        inner=first;
    }
#endif
}


#if defined(SYS_GBA) && !defined(SHOP_EXPOSURE)
// The suffix can run throughout the frame. Install the disjoint stair
// prefix only if a visibility ray actually crosses a staircase.
GBA_COLD_CODE __attribute__((noinline)) void installSteps() {
    renderCode::copy(__load_start_iwram3,__load_start_iwram3+(__shelf_begin-__cover_start),__cover_start);
}
#endif
