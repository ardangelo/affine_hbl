#pragma once
#include "encounter.hpp"
#include <runner.hpp>
#include <initializer_list>

namespace runner {
constexpr Part reflected(Part p) {
    p.mirror = true;
    return p;
}

// The full body comes into view as the shoulder camera pulls back. These
// coordinates describe the hip pivot, not the top of the sprite rectangle.
template<class Emit>
void travelPose(const Status& s, Emit emit) {
    const int t = s.travel;
    const bool vault = s.motion==Vault;
    const bool run = s.motion==Run;
    const bool moving = run || s.motion==Walk;
    const int center = 46 + s.lane;
    // Coil at shoulder scale before the full-body silhouette clears the rail.
    if (vault && t<=2) {
        const int x = center-23;
        emit(Head,x+9,98+5*t);
        emit(Ready,x+30,126+4*t);
        emit(Sleeve,x+20,127+3*t);
        emit(Coat,x,118+5*t);
        emit(Left,x-8,130+4*t);
        return;
    }
    if (vault && t>=5 && t<=14) {
        // Plant the left palm against the rail. Swing both boots across to
        // the right, trailing the near knee before the landing.
        constexpr int height[] = {103,98,94,90,87,86,86,88,92,97};
        constexpr int swing[] = {0,3,6,10,13,15,14,11,8,5};
        const int y = height[t-5], dx = swing[t-5], x = center-9+dx/3;
        emit(Crown,x-6,y-11);
        emit(Fold,x-11,y-3);
        emit(Plant,x-14,y+14);
        emit(Sleeved,x-12,y+6);
        emit(Pistol,x+10,y-5);
        emit(Tuck,x+8,y+6);
        emit(Boot,x+15+dx/3,y+12-dx/3);
        if (dx>=6) {
            emit(Leap,x+18,y+2-dx/3);
            emit(Heel,x+26,y-dx/2-2);
        } else {
            emit(Sole,x+13,y+12-dx);
        }
        emit(Tuck,x+9,y+3);
        return;
    }

    const int step = s.stride/3;
    constexpr int swing[] = {0,2,4,5,4,2,0,-2,-4,-5,-4,-2};
    constexpr int lift[] = {0,1,2,2,1,0};
    const int sway = moving ? swing[step] : 0;
    const int bob = moving ? lift[step%6]*(run ? 2 : 1) : 0;
    // Load the legs, then absorb the drop on the other side of the rail.
    constexpr int hip[] = {0,140,138,133,125,0,0,0,0,0,0,0,0,0,0,115,125,134,138,135,132};
    // Settle into cover without covering the left guard on the right approach.
    const int approach = t>52 ? t-52 : 0;
    const int y = vault ? hip[t] : 131-bob+approach;
    const int x = center + sway/3;
    const int lean = vault ? 4 : run ? 6 : 0;
    const int top = y-21+lean;
    const int arm = sway*(run ? 2 : 1);
    emit(Crown,x-7+lean+(run ? 1 : 0),top-12);
    emit(Back,x-8+lean/3,top);
    emit(Belt,x-8,y-2+lean/3);
    emit(Pistol,x+8+arm/3,top+(run ? 3 : 8)-arm/2);
    emit(Sleeved,x+5+arm/4,top+2);
    if (run) {
        emit(reflected(Pump),x-19+arm/4,top+3+arm/3);
    } else {
        emit(reflected(Sleeved),x-20+arm/4,top+2);
        emit(Fist,x-18+arm/3,top+10+arm/2);
    }
    for (int side : {-1,1}) {
        const int foot = x+side*5;
        const int phase = (step+(side<0 ? 6 : 0))%12;
        if (vault && t<vaultTicks) {
            emit(side<0 ? reflected(Bent) : Bent,foot-7,y);
            emit(Boot,foot-6+side*3,y+9);
        } else if (moving && phase>=1 && phase<=5) {
            // Heel leaves the ground, turns the sole towards the camera,
            // then extends to meet the floor as the other foot passes.
            const int heel = lift[phase]*(run ? 4 : 2);
            emit(phase==1 || phase==5 ? Boot : run ? Heel : Sole,
                 foot-6+side*(run ? 4 : 3),y+11-heel);
            emit(side<0 ? reflected(Bent) : Bent,foot-7,y);
        } else {
            // Walking keeps a foot grounded. Running has a flight phase.
            emit(side<0 ? reflected(Stride) : Stride,foot-(side<0 ? 9 : 6),y+(moving && !run ? bob : 0));
        }
    }
    emit(Shade,center-12,151+approach);
    emit(Shade,center-3,151+approach);
}
}
