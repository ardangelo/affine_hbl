#include "PlayerAnimation.hpp"
#include "game/World.hpp"

namespace play {
void animate(World& world, Player& p, const Movement& cfg, const Character& art,
             bool reloading, int recoil) {
    if (!p.bound || p.slot >= MaxMobjs) return;
    auto& actor = world.actor(p.slot);
    const int distance = __builtin_abs(actor.z.raw() - world.camera.z.raw());
    p.close = art.shoulder != bsp::InvalidId && p.motion != Vault &&
              p.zoom >= (p.close ? art.exitZoom : art.enterZoom) &&
              distance <= (p.close ? art.exitDistance : art.enterDistance);
    auto pose = art.idle;
    if (p.close) pose = reloading ? art.reload : recoil >= 3 ? art.kick : art.sight;
    else if (p.motion == Vault) pose = p.travel >= 7 && p.travel <= 16 ? art.tuck : art.plant;
    else if (p.crouch*6 >= cfg.riseTicks*5) pose = art.cover;
    else if (p.crouch*3 >= cfg.riseTicks) pose = art.rise;
    else if (p.aiming || reloading || recoil) pose = art.raise;
    else if (p.motion != Stand) {
        int stride=p.stride;
        bool strafe=p.side && (stride & 256);
#ifdef SHOP_GAME
        // The rotated gait already supplies the lateral silhouette.
        if (world.heading.spin) {
            strafe=false;
            stride=world.heading.gait;
        }
        world.spritePlan.gait=stride>>8;
#endif
        if (strafe) pose = art.strafe[p.side > 0];
        else if (p.motion == Run) pose = art.run[!(stride & 512)];
        else pose = art.walk[stride >> 8];
    }
    actor.type = p.close ? art.shoulder : art.full;
    SetMobjState(level::runtime,actor,pose);
    world.spritePlan.subject = p.slot;
    world.spritePlan.subjectLiftQ8 = p.close ? art.lift : 0;
}
} // namespace play
