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
PROJECT_CODE static void streetCover(Column& col,int plane) {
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
    const int u=side ? endColumn(z-b.z0,ray.dx<0,id) : clamp((x*(id ? 5461 : 6144))>>16,192);
    const int scale=(eye.focal*table.scale[limit(1536,(d+4)>>3)])>>8;
    const int bottom=(eye.horizon+(((eye.y-parkingY)*scale+2048)>>12))>>1;
    const int height=(sedanHeight*scale+4096)>>13;
    if (height<=0 || bottom<=0 || height>768) return;
    const int first=bottom-height;
    // Do not stand a second windshield on the bumper. As the viewer
    // moves broadside, lower the end outline to the deck at grazing incidence.
    int edge=coverTop[u];
    if (side) {
        const int slant=__builtin_abs(ray.dz)-(__builtin_abs(ray.dx)>>1);
        if (slant>0 && edge<slant>>2) edge=limit(48,slant>>2);
    }
    const int top=bound(first+((edge*height+64)>>7));
    const int end=bound(bottom);
    const auto* lut=light::ramp(124,light::fade(d));
    if (top<end) {
        const unsigned step=table.inverse(height);
        const unsigned phase=(top-first)*step+step/2;
        stripe(col.data()+top,carColumn(u),phase<<(10+carBits),step<<(10+carBits),end-top,lut);
    }
    if (top>=end) return;
    if (d<col.subjectDepth) col.visible=limit(top,col.visible);
    col.hits[++col.count]=unsigned(d)|(unsigned(top)<<16);
    col.hits[0]+=1u<<16;
}
