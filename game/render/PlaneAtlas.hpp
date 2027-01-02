// Intentionally included inside both plane loops. These are local
// scalars so the ARM and Thumb loops can keep their own register layouts.
// All positions are Q8. The texture scale is 13/8 texels per world unit.
    const bool streetView=bank==Street;
    const bool upper=v.deck>=lidY;
    const int base=v.deck;
    // Looking down a full flight, resume the affine paving at its foot.
    // The near floor and the intervening treads meet at the first nose.
    const int apron=v.apron,split=v.split;
    const int planeTop=streetView ? 512 : v.roof;
    const bool entry=upper && v.z+shutter.z-north<eastAt(36);
    // The long view up the service passage is visible before the
    // camera turns the corner. Keep its far end inside the 256 texels.
    const bool service=v.z+shutter.z-north>eastAt(84) && v.x-shutterCenter<northAt(50);
    // Keep the same world anchors in every filter bank. The second
    // hall and street use the west and east edges of the same atlas.
    // 192 rows cover the route, the two-unit apron and the exit cutaway with oblique rays.
    constexpr auto texel=[](int q) { return (13*q)>>3; };
    static_assert(texel(stockEnd+512+12*256-8*256)<192*256);
    const int left=service ? 216*256-texel(shutterCenter) :
                   entry ? 148*256-texel(shutterCenter) :
                   upper ? 72*256-texel(shutterCenter) :
                   streetView ? 232*256-texel(shutterCenter) :
                   bank ? 44*256-texel(shutterCenter) : 148*256-texel(shutterCenter);
    // At P08 the two atlas origins differ by 65 texels. Select the
    // origin with the projected landing, even before the boom crosses
    // the lip. Switching it with the camera shifts a repeating joint.
    const int origin=v.z+(entry ? 104*256 : upper ? -8*256 : 64*256);
    const int beyond=v.z+shutter.z-north<eastAt(36) ?
        v.z+(apron>=lidY ? 104*256 : 64*256) : origin;
#ifndef SHOP_EXPOSURE
    // The P08 steps change only the floor map. Keep the ceiling fixed.
    const int roofOrigin=entry ? v.z+64*256 : origin;
#endif
