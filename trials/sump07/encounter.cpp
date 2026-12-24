#include "encounter.hpp"
#include "game/level/Level.hpp"
#include <initializer_list>

static_assert(level::runtime.mapThings.count == 3, "Trial requires three wardens in encounter order");

bool Status::engaged(int i) const {
    return enemies[i].health > 0 && (i ? phase == Turbines : phase == Intake);
}

void Status::project(World& world) {
    // Ease down as left-lane targets approach the shoulder on the right strafe.
    const int lane = world.camera.x.raw();
    framing = lane<=0 ? 0 : lane>=768 ? 12 : lane/64;
    // Run immediately after rendering while the actor overlay is resident.
    for (int i=0; i<3; ++i) {
        auto& guard = enemies[i];
        if (!engaged(i)) continue;
        const auto& actor = world.actor(i);
        ProjectedPoint point{};
        if (!projectWorldPoint(world.camera, actor.x, actor.y + MapCoord::fromRaw(1024), actor.z, point))
            continue;
        guard.x = point.xQ8 >> 8;
        guard.y = point.yQ8 >> 8;
    }
}

void Status::reset(World& world) {
    TicCommand command{};
    command.reset = true;
    world.Tick(command);
    *this = {};
    health = 3;
    ammo = magazine;
    for (int i=0; i<3; ++i) {
        auto& g = enemies[i];
        g.health = i == 2 ? 3 : 2;
        g.untilShot = i == 2 ? 100 : 52;
    }
    lock = -1;
}

void Status::advance(World& world, unsigned keys) {
    auto& s = *this;
    if (s.phase >= Won) return;
    ++s.ticks;
    for (int* timer : {&cooldown, &s.recoil, &s.hurt, &s.hit, &s.block})
        if (*timer) --*timer;
    if (s.reload && !--s.reload) s.ammo = magazine;
    if (s.phase != Crossing && (keys & Reload) && s.ammo < magazine && !s.reload && !s.recoil)
        s.reload = reloadTime;

    TicCommand cmd{};
    // Vault over the first rail (z=7.25..8) without interrupting a magazine change.
    if (s.phase == Clear && (keys & (Push|Sprint)) && !reload) {
        s.phase = Crossing;
        motion = Vault;
    }
    const bool crossing = s.phase == Crossing;
    const int x = world.camera.x.raw();
    cmd.strafe = int((keys & Right) && x < 1152) - int((keys & Left) && x > -1152);
    if (crossing) {
        if (travel < vaultTicks) {
            // The committed vault brings the camera back to the lane center.
            cmd.forward = 1;
            cmd.strafe = int(x<0) - int(x>0);
        } else {
            // The level camera advances 64 Q8 units per step. Sprint uses two
            // steps in the same tic, clamping the last step after a pace change.
            const int remaining = (secondPost-world.camera.z.raw())/64;
            const bool run = keys & Sprint;
            cmd.forward = run && remaining>1 ? 2 : int(run || (keys & Push));
            motion = cmd.forward || cmd.strafe ? (run ? Run : Walk) : Stand;
            // Keep the planted foot continuous across gait changes.
            stride = motion==Stand ? 0 : (stride + (run ? 3 : 2)) % 36;
        }
        travel += cmd.forward;
    }
    const int goal = !crossing && (keys & Duck) ? rise : 0;
    cmd.vertical = int(s.crouch>goal) - int(s.crouch<goal);
    s.crouch -= cmd.vertical;
    world.Tick(cmd);
    if (crossing) {
        lane = world.camera.x.raw()/128;
        if (world.camera.z.raw() >= secondPost) {
            s.phase = Turbines;
            motion = Stand;
        }
    }
    s.lock = -1;
    if (!s.crouch) {
        for (int i=0; i<3; ++i) {
            if (engaged(i) && __builtin_abs(world.actor(i).x.raw()-world.camera.x.raw()) <= 288) {
                s.lock = i;
                break;
            }
        }
    }

    const bool raised = !s.crouch && !s.reload && (s.lock>=0 || s.recoil || (keys & Fire));
    if (raised && s.aim<4) ++s.aim;
    if (!raised && s.aim>0) --s.aim;
    if ((keys & Fire) && !s.crouch && !s.reload && !cooldown && s.ammo && !crossing) {
        --s.ammo;
        ++s.shots;
        cooldown = 10;
        s.recoil = 4;
        if (s.lock >= 0) {
            s.hit = 6;
            auto& g = s.enemies[s.lock];
            if (!--g.health) {
                play::RemoveMobj(world.actor(s.lock));
                if (!s.lock) s.phase = Clear;
                else if (!s.enemies[1].health && !s.enemies[2].health) s.phase = Won;
                s.lock = -1;
            }
        }
    }
    for (int i=0; i<3; ++i) {
        if (!engaged(i)) continue;
        auto& g = s.enemies[i];
        if (!--g.untilShot) {
            g.untilShot = cycle;
            if (s.crouch >= 5) s.block = 9;
            else {
                s.hurt = 10;
                if (!--s.health) s.phase = Lost;
            }
        }
        // Raise the rifle and change magazines for the first 40 tics after firing.
        if (g.untilShot == cycle) play::SetMobjState(level::runtime, world.actor(i), 1);
        if (g.untilShot == cycle-40) play::SetMobjState(level::runtime, world.actor(i), 0);
    }
}
