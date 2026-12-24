#pragma once
#include "encounter.hpp"
#include <runner.hpp>

// Compose front to back. The same pixel coordinates drive GBA OAM and Wasm.
// Anchor to the near side of the rail, leaving the middle clear for the reticle.
namespace runner {
template<class Emit>
void pose(const Status& s, Emit emit) {
    const int duck = s.crouch;
    const int aim = s.phase>=Won ? 0 : s.aim;
    const int kick = s.phase>=Won ? 0 : s.recoil;
    const int stride = s.phase == Crossing ? ((s.ticks >> 1) & 7) : 0;
    const int bob = stride < 4 ? stride : 8-stride;
    const int x = 13 + aim - duck - kick + (s.hurt > 5 ? -3 : 0);
    const int y = 99 + 3*duck + s.framing*(rise-duck)/rise + bob + (s.phase==Lost ? 30 : 0);
    const int reload = s.phase>=Won ? 0 : s.reload;
    const int elbow = y+28-aim-duck/2-(reload ? 3 : 0);
    int handX=0, handY=0;
    // The support hand catches the spent magazine, drops, then seats a fresh one.
    if (reload) {
        const int t = reloadTime-reload;
        const int lift = t<5 ? t : t>30 ? 35-t : 5;
        const int u = x+32, v = y+22-2*lift-duck;
        if (t>=5 && t<=30) {
            const int slide = t<16 ? t-5 : t<19 ? 12 : 30-t;
            handX = u+17+slide/3;
            handY = v+22+slide;
            emit(Hand,handX,handY);
            emit(Magazine,handX-3,handY-4);
        }
        emit(Reload,u,v);
    } else if (kick) {
        if (kick>=3) emit(Blast,x+51,y+2);
        else emit(Spark,x+52,y+3);
        if (kick>=2) emit(Kick,x+34,y+11-kick);
        else emit(Aim,x+36,y+14);
    } else if (duck>=3) {
        emit(Upright,x+34,y+17-2*duck);
    } else if (aim>=3) {
        emit(Aim,x+36,y+24-2*aim);
    } else {
        emit(Ready,x+32+aim,y+29-3*aim-duck*3);
    }
    emit(Sleeve,x+22+aim/2,elbow);
    emit(Head,x+8+aim+duck,y+duck+aim/2+(reload ? 3 : 0));
    if (handX) emit(Support,handX-22,handY+6);
    emit(Coat,x,y+20);
    emit(Left,x-8+duck/2,y+32);
}
} // namespace runner
