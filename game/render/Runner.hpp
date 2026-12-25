#pragma once
// Included in the actor overlay after Writer. Inspection and masked
// guards use normal art.
GBA_COLD_CODE Result emitRunner(Writer& w, const Candidate& c, int bottom) {
    unsigned pose=(c.patch->tileIndex-256)/16;
    if (pose>=17 || c.transform.pb || c.transform.pa<=0) return Result::Tiles;
    int x=c.cx, y=c.cy;
    const int a=2*c.transform.pa, d=2*c.transform.pd;
    if (pose==13) {
        x+=sdiv(6*256+a/2,a);
        const int shift=d<=96 ? 8 : d<=104 ? 4 : 0;
        if (shift) {
            pose=shift==8 ? 18 : 17;
            y-=sdiv(shift*256+d/2,d);
        }
    }
    // A doubled 64-square consumes 266 row cycles. The previous two
    // doubled 32-squares consumed 276. Retain the same projection scale.
    auto result=w.add(x-64,y-64,64,true,0,{int16_t(a),0,0,int16_t(d)});
    if (result!=Result::Ok) return result;
    auto& entry=w.out.oam[w.out.actorCount-1];
    entry.attr1|=3u<<14;
    // The first blocked screen row selects the first transparent source
    // row. Project after the aim crop, using the actual affine matrix.
    const int rows=bottom==160 ? 64 : max(0,min(64,32+(((bottom-y)*d)>>8)));
    entry.attr2|=streamRunner(w.out,pose,rows);
    return Result::Ok;
}
