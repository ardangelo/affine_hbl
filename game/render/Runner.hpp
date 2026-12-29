#pragma once
#ifdef SHOP_LONGPLAY
// Store four walk views and an extra head-on sprint. Mirror the other
// directions on the OBJ, without reversing the animation clock.
inline bool smallMirror(unsigned base,const SpritePlan& p) {
    const int v=p.runnerView;
    if (p.weapon && p.raise && p.actionBeat<2) return p.mirrorAim();
    if (p.coverPose) {
        if (p.coverPose>=31) {
            const unsigned dir=(p.coverPose-31)/4;
            return dir==1 || dir>=5;
        }
        return (p.coverPose>=13 && p.coverPose<=24) || p.coverPose>=28;
    }
    if (base==11 || base==12) return false;
    return v==1 || v>=6;
}
#endif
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
    const bool left=
#ifdef SHOP_TEAM
        plan.scene ? plan.reflected :
#endif
        close ? plan.sightX<x :
#ifdef SHOP_LONGPLAY
        smallMirror(pose,plan);
#else
        plan.mirrorAim();
#endif
#ifdef SHOP_TEAM
    // Lock the supporting palm to the rendered rail, including on the
    // return approach. Use the same affine scale as the visible drawing.
    const unsigned hold=plan.scene-SpritePlan::vaultPlant;
    if (hold<3) {
        constexpr int palmX[]={15,19,17}, palmY[]={41,49,53};
        const int contact=x-sdiv(14*256+a/2,a);
        const auto rail=turns::elbow::runner[min(119,max(0,contact/2))].surface;
        if (rail.bottom>rail.top) {
            x=contact+sdiv((32-palmX[hold])*256+a/2,a);
            y=rail.top+rail.bottom-sdiv((palmY[hold]-32)*256+d/2,d);
        }
    }
    // Ease the different eye positions into line across the crop change.
    // Apply the offset before clipping and socket projection, on either side.
    if (plan.fullBody && plan.zoom && plan.zoom<8 && (plan.raise || (plan.sightKey>=4 && !plan.scene))) {
        if (plan.subjectLiftQ8) {
            const int shift=3*(8-plan.zoom);
            x+=left ? -shift : shift;
            // The projected ray must stay on the chosen side of the eye.
            if (close) x=left ? max(x,plan.sightX+1) : min(x,int(plan.sightX));
        } else {
            const int step=min(plan.zoom-1,8-plan.zoom);
            x+=left ? 2*step : -2*step;
            if (!plan.scene) y+=5*step;
        }
    }
#endif
    const int scale=left ? -a : a;
    auto result=w.add(x-64,y-64,64,true,RunnerTile+pose,{int16_t(scale),0,0,int16_t(d)});
    if (result!=Result::Ok) return result;
    auto& entry=w.out.oam[w.out.actorCount-1];
    entry.attr1|=3u<<14;
    return Result::Ok;
}
