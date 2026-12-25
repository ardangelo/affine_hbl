#ifdef SHOP_GAME
#include "Encounter.hpp"
#include "Layout.hpp"
#include "Corner.hpp"
#include "game/play/PlayerAnimation.hpp"
#include <initializer_list>

namespace shop {
namespace {
using play::nameId;
static_assert(level::runtime.mapThings.count==4 && level::mapThings[0].stableId==nameId("Lookout") &&
              level::mapThings[1].stableId==nameId("Mechanic") && level::mapThings[2].stableId==nameId("Chief") &&
              level::mapThings[playerSlot].stableId==nameId("Runner"));

constexpr auto watch=play::stateNamed("watch"), swap=play::stateNamed("reload");
static_assert(watch!=bsp::InvalidId && swap!=bsp::InvalidId);
constexpr int muzzleOffset=56;

bool clearPath(const Mobj& p,int dx,int height,const Mobj& guard) {
    return guard.z>p.z && spatial::clearSegment(
        {p.x.raw()+dx,p.y.raw()+height,p.z.raw(),p.sector},
        {guard.x.raw(),guard.y.raw()+targetHeight,guard.z.raw(),guard.sector});
}
}

bool Status::engaged(int i) const {
    return enemies[i].health>0 && (i ? phase==Gallery || phase==Crossing : phase==Arcade);
}

void Status::project(World& world) {
    // Run after rendering while the actor overlay is resident. HUD pixels
    // are output only and cannot feed back into selection or damage.
    for (int i=0;i<3;++i) {
        auto& g=enemies[i];
        g.x=g.y=-256;
        if (!engaged(i)) continue;
        int x, y;
        if (guardPoint(world,i,x,y)) { g.x=x; g.y=y; }
    }
}

void Status::reset(World& world, bool explore) {
    TicCommand command{};
    command.reset=true;
    world.Tick(command);
    *this={};
    freeRun=explore;
    health=3;
    ammo=magazine;
    for (int i=0;i<3;++i) {
        enemies[i].health=i==2 ? 3 : 2;
        enemies[i].untilShot=i==2 ? 100 : i==1 ? 68 : 52;
    }
    lock=-1;
    if (!runner.bind(world,playerSlot,movement)) { phase=Lost; return; }
    camera.update(world,runner,movement,viewConfig,true);
    animate(world);
}

void Status::advance(World& world,unsigned keys) {
    if (phase>=Won) return;
    ++ticks;
    for (int* timer: {&cooldown,&recoil,&hurt,&hit,&block})
        if (*timer) --*timer;
    if (reload && !--reload) ammo=magazine;
    if (!runner.travel && (keys&Reload) && ammo<magazine && !reload && !recoil) reload=reloadTime;

    move(world,keys);
    const auto& p=world.actor(playerSlot);
    if (freeRun) {
        phase=p.z.raw()>=gate.z ? Gallery : p.z.raw()>firstRail ? Crossing : Arcade;
    } else if (!enemies[0].health) {
        phase=p.z.raw()>=gate.z ? Gallery :
              runner.travel || p.z.raw()>firstRail ? Crossing : Clear;
    }
    const int last=lock;
    lock=-1;
    obstructed=0;
    int score=32767;
    const int muzzle=800-runner.crouch*84;
    for (int i=0;runner.aiming && i<3;++i) {
        if (!engaged(i)) continue;
        const auto& a=world.actor(i);
        const int range=a.z.raw()-p.z.raw();
        const int offset=__builtin_abs(a.x.raw()-p.x.raw()-muzzleOffset);
        const int error=offset-(i==last ? 64 : 0);
        if (range<=0 || error>224+range/20 || error>=score) continue;
        if (!clearPath(p,muzzleOffset,muzzle,a)) { obstructed=1; continue; }
        if (!targetVisible(world,i)) continue;
        lock=i;
        score=error;
    }
    if (lock>=0) obstructed=0;
    // Holding R+A on entry waits for the muzzle to rise above the rail.
    if (runner.aiming && (keys&Action) && !obstructed && runner.crouch<4 && !reload && !cooldown && ammo) {
        --ammo;
        ++shots;
        cooldown=10;
        recoil=4;
        if (lock>=0) {
            hit=6;
            if (!--enemies[lock].health) {
                play::RemoveMobj(world.actor(lock));
                if (!freeRun) {
                    if (!lock) phase=p.z.raw()>firstRail ? Crossing : Clear;
                    else if (!enemies[1].health && !enemies[2].health) phase=Won;
                }
                lock=-1;
            }
        }
    }
    for (int i=0;!freeRun && i<3;++i) {
        if (!engaged(i)) continue;
        auto& g=enemies[i];
        auto& actor=world.actor(i);
        if (!--g.untilShot) {
            g.untilShot=cycle;
            if (!clearPath(p,0,832-runner.crouch*92,actor)) block=9;
            else {
                hurt=10;
                handicam.hitSide=actor.x<p.x ? -1 : 1;
                if (!--health) { phase=Lost; break; }
            }
            play::SetMobjState(level::runtime,actor,swap);
        } else if (g.untilShot==cycle-40) play::SetMobjState(level::runtime,actor,watch);
    }
    follow(world,keys);
    animate(world);
}

bool Status::follow(World& world,unsigned keys,bool snap) {
    const auto& p=world.actor(playerSlot);
    auto view=viewConfig;
    // Bring the eye through the archway before the runner settles at the
    // next rail. A six-unit boom would stop 1/4 unit behind its jamb.
    const int past=p.z.raw()-gate.z;
    if (past>0) view.normal.distance-=past<1024 ? past/4 : 256;
    if (keys&HandCam) {
        static_assert(zoomTicks==8 && reloadTime==36);
        const int rearSpace=p.z.raw()-profile::firstZ-view.normal.distance-view.normal.lagZ-view.margin-16;
        handicam.apply(view,runner,ticks,recoil,hurt,reload,rearSpace);
    } else {
        handicam={};
    }
    const int previous=world.camera.x.raw();
    if (!camera.update(world,runner,movement,view,snap)) return false;
    // Slide inward before each jamb and release the shoulder after crossing.
    auto& eye=world.camera;
    const auto& room=spatial::bounds(world.diagnostics.currentSector);
    unsigned next = world.diagnostics.currentSector;
    if constexpr (profile::forks) {
        next = level::sectors[world.diagnostics.currentSector].opening;
        if (next<profile::gates && profile::exitCounts[world.diagnostics.currentSector]==2 &&
            !(level::cameraPath::routes[world.cameraRoute].rooms & (1u<<level::openings[next].next)))
            ++next;
    }
    const auto& opening=level::openings[next < profile::gates ? next : profile::gates-1];
    const int dz=eye.z.raw()-opening.z;
    const int inset=320+(dz < -256 ? dz+256 : 0);
    int lo=room.left+256, hi=room.right-256;
    if (dz<=0) {
        if (lo<opening.left+inset) lo=opening.left+inset;
        if (hi>opening.right-inset) hi=opening.right-inset;
    }
    if (world.diagnostics.currentSector && !snap) {
        // Limit the catch-up step when the portal no longer clips X.
        if (lo<previous-128) lo=previous-128;
        if (hi>previous+128) hi=previous+128;
    }
    const int x=eye.x.raw();
    eye.x=WorldX::fromRaw(x<lo ? lo : x>hi ? hi : x);
    return true;
}


namespace {
constexpr int radius=movement.body.radius, minGap=viewConfig.minimum;
bool passage(int x,int z) {
    if (z<profile::firstZ+minGap+64) return false;
    // At a split spatial::step tests only the aperture the body occupies.
    for (const auto& opening : level::openings) {
        if constexpr (profile::forks)
            if (profile::exitCounts[level::linedefs[opening.linedef].frontSector]>1) continue;
        if (z>=opening.z-radius && z<=opening.z+minGap &&
            (x-radius<opening.left || x+radius>opening.right)) return false;
    }
    return true;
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

namespace {
// A walk records all fork choices, including those behind the player.
// Replace only the current choice, so backing through a merge retraces it.
void selectBranch(World& w, unsigned room) {
    namespace path = level::cameraPath;
    if constexpr (profile::forks) {
        const unsigned previous = path::routes[w.cameraRoute].rooms;
        if (previous & (1u<<room)) return;
        unsigned best = 0;
        for (const auto& route : path::routes) {
            if (!(route.rooms & (1u<<room))) continue;
            unsigned shared = previous & route.rooms, score = 1;
            while (shared) { shared &= shared-1; ++score; }
            if (score > best) {
                best = score;
                w.cameraRoute = &route-path::routes;
            }
        }
    }
}
}

void Status::move(World& w,unsigned keys) {
    play::PlayerCommand cmd{bool(keys&Right)-bool(keys&Left),bool(keys&Push)-bool(keys&Back),
                            bool(keys&Sprint),bool(keys&Aim),bool(keys&Action),bool(reload)};
    cmd.allowed=passage;
    if constexpr (profile::forks) {
        if (freeRun) {
#ifndef STAGE_CAMERA
            const auto& player = w.actor(playerSlot);
            if (profile::exitCounts[player.sector]==2) {
                const auto* pair = level::openings+level::sectors[player.sector].opening;
                // Choose before the first fork curve or the start of the lift.
                int start = pair[0].z-spatial::approach-radius;
                for (const auto& segment : level::cameraPath::paths)
                    if (level::cameraPath::images[segment.image].room==player.sector &&
                        level::cameraPath::images[segment.exitImage].room!=player.sector &&
                        segment.start<start) start=segment.start;
                if (player.z.raw()<=start) {
                    const bool upper = player.x.raw()>0;
                    selectBranch(w,pair[upper==(pair[1].bottom>pair[0].bottom)].next);
                }
            }
#endif
            cmd.previewRooms = level::cameraPath::routes[w.cameraRoute].rooms;
        }
    }
    // Let a held direction traverse both counters. The normal movement
    // sweep still validates the landing and decides whether a vault is legal.
    if (freeRun && runner.canVault && !cmd.aim &&
        cmd.forward*(runner.landing-w.actor(playerSlot).z.raw())>0)
        cmd.action=true;
    for (int i=0;!freeRun && i<3;++i) {
        if (enemies[i].health) {
            cmd.forwardLimit=w.actor(i).z.raw()-832;
            break;
        }
    }
    w.Tick(runner,movement,cmd);
    if constexpr (profile::forks) selectBranch(w,w.actor(playerSlot).sector);
}

void Status::animate(World& w) {
    auto& p=w.actor(playerSlot);
    // Sleeping guards are only previewed from inside the approach to
    // the opening. Reserve the outer lanes for the active encounter.
    const bool preview=p.x.raw()>=gate.left+radius && p.x.raw()<=gate.right-radius;
    // A passed guard would sit between the runner and the follow camera.
    // Restore it on the return trip without changing its combat state.
    for (int i=freeRun ? 0 : 1;i<3;++i) {
        auto& guard=w.actor(i);
        // Stop drawing the lookout before the close-up crosses the
        // counter. Clipping that sprite against the rail is too costly.
        const int clearance = i==0 ? 2*256 : 0;
        const bool ahead = !freeRun || guard.z.raw()-p.z.raw()>clearance;
        guard.active=enemies[i].health && ahead && (!i || phase!=Arcade || preview);
    }
    w.spritePlan.focus=lock<0 ? InvalidMobjId : MobjId(lock);
    w.spritePlan.overlayEntries=hudEntries;
    w.spritePlan.overlayCycles=hudCycles;
    play::animate(w,runner,movement,art,reload,recoil);
}

void Session::input(World& world, unsigned held, unsigned pressed) {
    using event::Key;
    using event::mask;
    if (pressed & mask(Key::Start)) {
        hideHud = false;
        if (held & mask(Key::Select)) {
            mode = Inspect;
            TicCommand reset{};
            reset.reset = true;
            world.Tick(reset);
        } else {
            status.reset(world, !(held & mask(Key::R)));
            mode = Running;
        }
        return;
    }
    if (mode == Inspect || status.phase >= Won) return;
    if (pressed & mask(Key::Select) && mode != Ready) {
        mode = mode == Running ? Paused : Running;
        return;
    }
    if (mode != Running) {
        if (pressed & mask(Key::B)) handheld = !handheld;
        if (mode == Ready) world.Tick();
        else if (pressed & mask(Key::A)) hideHud = !hideHud;
        return;
    }
    unsigned keys = handheld ? HandCam : 0;
    if (held & mask(Key::Left)) keys |= Left;
    if (held & mask(Key::Right)) keys |= Right;
    if (held & mask(Key::Down)) keys |= Back;
    if (held & mask(Key::Up)) keys |= Push;
    if (held & mask(Key::L)) keys |= Sprint;
    if (held & mask(Key::R)) keys |= Aim;
    if (held & mask(Key::A)) keys |= Action;
    if (held & mask(Key::B)) keys |= Reload;
    status.advance(world, keys);
}
} // namespace shop
#endif
