#pragma once
// Included in the actor overlay after Writer. Inspection and masked
// guards use normal art.
GBA_COLD_CODE Result emitRunner(Writer& w, const Candidate& c, const SpritePlan& plan) {
    unsigned pose=(c.patch->tileIndex-RunnerTile)/16;
    if (pose>=17 || c.transform.pb || c.transform.pa<=0) return Result::Tiles;
    int x=c.cx, y=c.cy;
    const int a=2*c.transform.pa, d=2*c.transform.pd;
    if (pose==13 && !(plan.actionBeat || plan.coverPose || plan.raise)) {
        x+=sdiv(6*256+a/2,a);
        const int shift=d<=96 ? 8 : d<=104 ? 4 : 0;
        if (shift) {
            pose=shift==8 ? 18 : 17;
            y-=sdiv(shift*256+d/2,d);
        }
    }
    // A doubled 64-square consumes 266 row cycles. The previous two
    // doubled 32-squares consumed 276. Retain the same projection scale.
    // Reflect the entire aim cell in hardware. Supply the sign before
    // matrix interning so an actor sharing our scale remains untouched.
    // At the shoulder the eye is centered. Switch the art as the
    // projected ray crosses it, independent of the camera's easing.
    const bool close=(pose==14 || pose==15) && plan.raise && plan.sightX!=-256;
    const bool left=close ? plan.sightX<x : plan.mirrorAim();
    const int scale=left ? -a : a;
    auto result=w.add(x-64,y-64,64,true,RunnerTile+pose,{int16_t(scale),0,0,int16_t(d)});
    if (result!=Result::Ok) return result;
    auto& entry=w.out.oam[w.out.actorCount-1];
    entry.attr1|=3u<<14;
    return Result::Ok;
}
