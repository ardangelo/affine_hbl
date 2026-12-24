#include "encounter.hpp"
#include "station.hpp"
#include "game/play/PlayerAnimation.hpp"

namespace {
using namespace station;
constexpr int radius=movement.body.radius, minGap=viewConfig.minimum;
bool passage(int x,int z) {
    return z>=profile::firstZ+minGap+64 && (z<gate.z-radius || z>gate.z+minGap ||
           (x-radius>=gate.left && x+radius<=gate.right));
}

using play::stateNamed;
constexpr play::Character art{
    play::findNamed(level::runtime.thingTypes,"runner"), stateNamed("idle"),
    {stateNamed("stepL"),stateNamed("passL"),stateNamed("stepR"),stateNamed("passR")},
    {stateNamed("runL"),stateNamed("runR")}, {stateNamed("left"),stateNamed("right")},
    stateNamed("cover"),stateNamed("rise"),stateNamed("plant"),stateNamed("tuck"),stateNamed("raise"),
    play::findNamed(level::runtime.thingTypes,"shoulder"),
    stateNamed("sight"),stateNamed("recoil"),stateNamed("magazine"),512
};
static_assert(art.valid() && art.shoulder!=bsp::InvalidId && level::mapThings[playerSlot].type==art.full);
}

void Status::move(World& w,unsigned keys) {
    play::PlayerCommand cmd{bool(keys&Right)-bool(keys&Left),bool(keys&Push)-bool(keys&Back),
                            bool(keys&Sprint),bool(keys&Aim),bool(keys&Action),bool(reload)};
    cmd.allowed=passage;
    for (int i=0;i<3;++i) {
        if (enemies[i].health) {
            cmd.forwardLimit=w.actor(i).z.raw()-832;
            break;
        }
    }
    w.Tick(runner,movement,cmd);
}

void Status::animate(World& w) {
    auto& p=w.actor(playerSlot);
    // Sleeping guards are only previewed from inside the approach to
    // the opening. Reserve the outer lanes for the active encounter.
    const bool preview=p.x.raw()>=gate.left+radius && p.x.raw()<=gate.right-radius;
    for (int i=1;i<3;++i)
        w.actor(i).active=enemies[i].health && (phase!=Intake || preview);
    w.spritePlan.focus=lock<0 ? InvalidMobjId : MobjId(lock);
    w.spritePlan.overlayEntries=hudEntries;
    w.spritePlan.overlayCycles=hudCycles;
    play::animate(w,runner,movement,art,reload,recoil);
}
