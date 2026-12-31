// Run the production host, including the software sampler and the HUD.
#include "tools/play/host.cpp"
#include "game/render/ReflectedLight.hpp"
#include "game/render/Elbow.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

#include "game/shop/Spread.hpp"
#include "game/render/RunnerArt.hpp"
#include <cstring>

using namespace shop;
#include "tests/illustrations.inc"

static void playKeys(unsigned keys, int count) {
    while (count--) {
        advance(keys | HandCam);
        paint();
        assert(!status.drops && !status.rejects && !status.conflicts);
        assert(world->spriteDiagnostics.peakCycles<=ObjScanlineCycles);
        for (unsigned row=0; row<160; ++row) {
            assert(frame.flags[row]==1 || frame.flags[row]==3);
            if (frame.flags[row]==3) {
                auto front=renderLayer(frame,row,0), back=renderLayer(frame,row,1);
                assert(front.left==back.right || back.left==front.right);
            }
        }
    }
}

static void checkWeapons() {
    for (unsigned kit=Pistol;kit<=Subgun;++kit) {
        restart();
        for (unsigned i=Pistol;i<kit;++i) status.cycleGun(*world);
        const int capacity=weapons[kit].capacity;
        assert(status.ammo==capacity);
        playKeys(Aim,12);
        playKeys(Aim|Action,1);
        assert(status.shots==1 && status.ammo==capacity-1);
        playKeys(Aim,32);
        playKeys(Aim|Action,1);
        assert(status.shots==2 && status.ammo==capacity-2);
        playKeys(Aim,32);
        playKeys(Aim|Reload,1);
        assert(status.reload);
        playKeys(0,80);
        assert(!status.reload && status.ammo==capacity);
    }
}

int main(int argc,char** argv) {
    if (argc==2 && !std::strcmp(argv[1],"illustrations")) {
        illustrationsTests();
        return 0;
    }
    checkWeapons();
    restart();
    playKeys(0,2);
    playKeys(Push|Sprint,80);
    playKeys(0,15);
    playKeys(Right,133);
    playKeys(0,15);
    playKeys(Left,133);
    std::puts("Weapon handling, OBJ budget and floor windows passed");
}
