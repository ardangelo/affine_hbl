#pragma once
#include <stdint.h>

namespace shop {
enum Weapon : uint8_t { Unarmed, Pistol, Rifle, Shotgun, Subgun, WeaponCount };

// First elapsed tic of each visible pose, then the refill boundary.
// Lower, cant, eject, clear, fetch, align, seat, reach, pull, release,
// recover and return to sight. The pistol uses the thumb at the slide stop.
inline constexpr uint8_t reloadKeys[WeaponCount][13]={
    {},
    {0,3, 7,10,14,19,23,30,36,41,44,47,50},
    {0,5,11,18,24,32,39,44,50,55,59,65,71},
    {0,5,12,17,22,30,36,41,47,54,56,58,60},
    {0,4, 8,11,16,23,30,32,34,37,38,40,41}
};
constexpr int reloadTime(Weapon gun) { return reloadKeys[gun][12]; }
constexpr unsigned reloadFrame(Weapon gun,int remaining) {
    const auto& keys=reloadKeys[gun];
    const int t=keys[12]-remaining;
    unsigned frame=0;
    while (frame<11 && t>=keys[frame+1]) ++frame;
    return frame;
}
constexpr unsigned reloadCue(Weapon gun,int remaining) {
    if (remaining<=0 || !gun) return 0;
    const auto& keys=reloadKeys[gun];
    const int t=keys[12]-remaining;
    return t==keys[2] ? 1 : t==keys[6] ? 2 : t==keys[8] ? 3 : t==keys[9] ? 4 : 0;
}

// One simulation clock. The shot lands before the hands move, but the
// operator flinches on the discharge itself. Both springs carry momentum
// between shots. Rendering only reads the result.
struct Kick {
    int16_t x{}, y{};                 // Q10 muzzle slopes, right and up
    int16_t cameraX{}, cameraY{};     // Q8 shoulder shift and framing impulse
    int16_t vx{}, vy{}, pan{}, tilt{};
    Weapon active{};
    uint8_t spread{};

    struct Spring {
        uint8_t pull, carry;
        void step(int16_t& position, int16_t& velocity) const {
            // Round the new position toward zero so the last fraction of
            // a step can't leave a permanent bias in a resting sight.
            const int next=((32-pull)*position+carry*velocity)/32;
            velocity=next-position;
            position=next;
        }
    };
    struct Response {
        Spring hands, camera;
        uint8_t lift, width, jolt, shake;
    };
    static constexpr Response response[WeaponCount]={
        {},
        {{20,11},{27, 9},228, 6,108,3}, // pistol
        {{ 2,16},{ 3,11}, 90, 3, 82,4}, // rifle
        {{ 4,18},{ 8,17},248, 7,200,6}, // shotgun
        {{ 6,14},{24,12}, 42, 5, 68,4}, // subgun
    };

    void step() {
        if (!active) return;
        const auto& r=response[active];
        r.hands.step(x,vx);
        r.hands.step(y,vy);
        r.camera.step(cameraX,pan);
        r.camera.step(cameraY,tilt);
        if (spread) --spread;
        if (!(x|y|vx|vy|cameraX|cameraY|pan|tilt|spread)) active=Unarmed;
    }

    void fire(Weapon weapon, unsigned shots, bool unaimed) {
        // A few same-side pulls let a burst wander before reversing.
        // Use a different phase for the camera operator's shoulder.
        static constexpr int8_t drift[]={-5,6,3,-7,-4,-2,8,4,-6,3,7,-4,-8,5,2,-3};
        active=weapon;
        const auto& r=response[weapon];
        const int side=drift[shots&15], shoulder=drift[(shots+6)&15];
        vx+=side*(r.width+spread+(unaimed ? 4 : 0));
        vy+=r.lift+shoulder*(weapon==Subgun ? 4 : 1)+(unaimed ? 12 : 0);
        cameraX-=shoulder*(r.shake+spread/4);
        cameraY+=r.jolt+side*2;
        // Four tics to recover from each subgun round. The widening
        // briefly persists after a burst, even across a short pause.
        if (weapon==Subgun) spread=spread<12 ? spread+4 : 16;
    }
};
} // namespace shop
