// Included inside the elbow raster. The background is already in Column.
// Write only the occupied vertical span, leaving the sky and walls above it.
EWRAM_BSS int16_t parked[120];
PROJECT_CODE static void streetCover(Column& col,int plane) {
    const auto& eye=col.eye;
    const auto ray=col.ray;
    const bool side=plane<0;
    int d=side ? rayLength(__builtin_abs(-plane-eye.x),ray.dx)
               : rayLength(__builtin_abs(plane-eye.z),ray.dz);
    if (d<64 || d>=int(col.hits[0]&65535)) return;
    const int z=eye.z+ray.zAt(d)+shutter.z-north;
    const int id=z<(streetBays[1].z1+streetBays[2].z0)/2 ? 1 :
                 z<(streetBays[2].z1+streetBays[3].z0)/2 ? 2 : 3;
    const auto& box=level::cameraPath::street[id];
    const bool car=id!=3;
    const int x=eye.x+ray.xAt(d)-shutterCenter;
    int u, bonnet=0;
    if (side) {
        const int t=z-box.z0;
        if (car) {
            // End views include the windshield, which sits behind the
            // bumper. A glancing ray leaves the body before reaching it.
            // Cap each column at the highest part of the profile it meets.
            const int reach=ray.dz>0 ? box.z1-z : t;
            const int extent=rayLength(clamp(reach,1025),ray.dz);
            const int inset=limit(40,(__builtin_abs(ray.dx)*extent)>>13);
            bonnet=coverTop[id==1 ? 95-inset : inset];
            u=(id==1 ? 96 : 144)+clamp((t*12)>>8,48);
        } else u=240+clamp(t>>5,48);
    } else if (car) {
        // Park the nose inwards. The sill recedes by one world unit
        // across the width of the parking space.
        const int span=id==1 ? x-box.x0 : box.x1-x;
        u=clamp((span*(id==1 ? 2731 : 2458))>>16,96);
        const int delta=ray.dz>0 ? 95-u : u;
        d+=rayLength((delta*682)>>8,ray.dz);
        if (id==2) u=95-u; // the second car backs into the lane
    } else u=192+clamp(((x-box.x0)*2458)>>16,48);
    if (d>=int(col.hits[0]&65535)) return;
    const int base=parkingY;
    const int scale=col.scale(d);
    const int bottom=(eye.horizon+(((eye.y-base)*scale+2048)>>12))>>1;
    const int height=((car ? sedanHeight : cabinetHeight)*scale+4096)>>13;
    if (height<=0 || bottom<=0 || height>768) return;
    const int silhouette=bonnet>coverTop[u] ? bonnet : coverTop[u];
#ifdef SHOP_LONGPLAY
    u>>=2;
    constexpr int bits=4;
#else
    constexpr int bits=6;
#endif
    const int first=bottom-height;
    const int top=bound(first+((silhouette*height+32)>>6));
    const int end=bound(bottom);
    if (top>=end) return;
    const auto* lut=light::ramp(124,light::fade(d));
    const unsigned step=table.inverse(height);
    const unsigned phase=(top-first)*step+step/2;
    stripe(col.data()+top,coverInk+(u<<bits),phase<<(10+bits),step<<(10+bits),end-top,lut);
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;
}
