#ifdef SHOP_GAME
#include "Corner.hpp"
#include "Encounter.hpp"
#include "Layout.hpp"
#include "game/play/PlayerAnimation.hpp"
#include "system/RenderCode.hpp"
#include "system/Optimize.hpp"
#include "math/division.hpp"
#include <new>
#include <initializer_list>

namespace shop {
namespace {
#ifdef STAGE_CAMERA
namespace path = draft;
#else
namespace path = level::cameraPath;
static_assert(path::start < gate.z && path::end > gate.z);
static_assert(sizeof(path::left) == sizeof(path::right));
static_assert(sizeof(path::left)/sizeof(*path::left) == 1+(path::end-path::start)/32);
#endif
constexpr bool stationary(const bsp::MapThing& guard) {
    return !guard.velocityXQ8 && !guard.velocityYQ8 && !guard.velocityZQ8 && !guard.patrolHalfQ8;
}
static_assert(stationary(level::mapThings[1]) && stationary(level::mapThings[2]));
static_assert(level::mapThings[1].zQ8 < level::mapThings[2].zQ8);
alignas(Camera) EWRAM_BSS uint8_t storage[sizeof(Camera)];
EWRAM_BSS Camera* reference;
EWRAM_BSS Mobj foreground[MaxMobjs]{};
EWRAM_BSS bool prepared;
constexpr auto watch = play::stateNamed("watch"), reload = play::stateNamed("reload");
EWRAM_BSS ProjectedPoint sights[3];
EWRAM_BSS turns::CurveView current{};

int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}
int mix(int a, int b, int fraction) {
    return a + (((b-a)*fraction+128)>>8);
}
bool inside(int z) { return z > path::start && z < path::end; }
}

// Only two static views in this profile. Finish both before the first
// publication so a sprint, reversal or restart can never wait on the cache.
void prepareCorner() {
    if (prepared) return;
    turns::initialize();
    reference = new (storage) Camera{};
    reference->y = MapCoord::fromRaw(384);
    reference->projection.setVerticalFov(Angle{13653}); // 75 degrees
    reference->projection.setPitch(SignedAngle{-2731});
    reference->z = MapCoord::fromRaw(path::anchors[1]);
    turns::request(*reference, MapCoord::fromRaw(path::anchors[0]),
                   MapCoord::fromRaw(path::anchors[1]));
    for (unsigned side=0; side<2; ++side) {
        if (turns::needsGeometry(side) && !turns::buildGeometry(*reference,side)) return;
        turns::beginSampling();
        while (turns::progress[side] < turns::complete)
            turns::sample(side,turns::layers(side));
    }
    play::SpawnMapThings(level::runtime,foreground);
    for (auto& actor : foreground) actor.active = false;
    for (unsigned i=0; i<4; ++i) {
        auto& guard = foreground[1+i/2];
        guard.active = true;
        play::SetMobjState(level::runtime,guard,(i&1) ? reload : watch);
        const bool ok = turns::capturePose(i,*reference,foreground);
        guard.active = false;
        if (!ok) return;
    }
    // Project once with the actor overlay resident. Simulation can then
    // check visibility even when a different overlay owns IWRAM.
    renderCode::actors();
    for (int i : {1,2}) {
        const auto& guard = foreground[i];
        if (!projectWorldPoint(*reference,guard.x,guard.y+MapCoord::fromRaw(targetHeight),
                               guard.z,sights[i])) return;
    }
    prepared = true;
}

// Signed travel is sampled directly. A hold, reversal or missed refresh
// needs no special timeline state. Both rails include their two anchors.
bool curveView(const Camera& eye, int z, turns::CurveView& out) {
    if (!inside(z)) return false;
    const int offset = z-path::start;
    const int i = offset>>5, t = (offset&31)*8;
    const int x = clamp(eye.x.raw(),path::lane[0],path::lane[1]);
    const int lane = udiv((x-path::lane[0])*256, path::lane[1]-path::lane[0]);
    auto sample = [&](int16_t path::Knot::*field) {
        const int left = mix(path::left[i].*field,path::left[i+1].*field,t);
        const int right = mix(path::right[i].*field,path::right[i+1].*field,t);
        return mix(left,right,lane);
    };
    // Apply the live lens, pitch and Handicam offsets within the authored
    // envelope. Never feed the warped eye back into collision or damping.
    auto lens = eye.projection;
    const int pitch = clamp(lens.pitch.raw(),path::pitch[0],path::pitch[1]);
    const int fov = clamp(lens.verticalFov.raw(),path::fov[0],path::fov[1]);
    if (pitch != lens.pitch.raw()) lens.setPitch(SignedAngle{int16_t(pitch)});
    if (fov != lens.verticalFov.raw()) lens.setVerticalFov(Angle{uint16_t(fov)});
    out = {sample(&path::Knot::right), sample(&path::Knot::forward),
           sample(&path::Knot::cosine), sample(&path::Knot::sine), x,
           clamp(eye.y.raw(),path::height[0],path::height[1]),
           (lens.focalDistance+128)>>8, lens.horizon, path::mirror};
    return true;
}

bool targetVisible(World& w, int slot) {
    turns::CurveView view;
    if (!prepared || !curveView(w.camera,w.actor(playerSlot).z.raw(),view)) return true;
    int x, y;
    // Allow for this tic's follow and aim adjustment at the frame edges.
    return slot && turns::locate(view,*reference,sights[slot],x,y) &&
           x >= 8 && x < 232 && y >= 8 && y < 152;
}

bool guardPoint(World& w, int slot, int& x, int& y) {
    const auto& actor = w.actor(slot);
    if (!actor.active) return false;
    if (w.diagnostics.reserved)
        return slot && turns::locate(current,*reference,sights[slot],x,y);
    ProjectedPoint point{};
    if (!projectWorldPoint(w.camera,actor.x,actor.y+MapCoord::fromRaw(targetHeight),
                           actor.z,point)) return false;
    x = point.xQ8>>8;
    y = point.yQ8>>8;
    return true;
}

bool renderCorner(World& w, RenderFrame& frame, LightingFrame& lights, MapDepthFrame& depth,
                  ObjFrame& page) {
    const int z = w.actor(playerSlot).z.raw();
    if (!prepared || !curveView(w.camera,z,current)) return false;
    auto pose = [&](int id) -> unsigned {
        const auto& g = w.actor(id);
        return g.active ? 2*id-1 + (g.state == reload) : 0;
    };
    turns::showPoses(pose(1),pose(2));
    turns::backdrop(current,*reference,page);
    page.root = gate.next;
    for (auto& e : page.entrances) e = {};
    auto& d = w.diagnostics;
    d.reserved = z-path::start;
    d.primaryHits = 160;
    d.secondaryHits = d.emptyRows = d.rejectedHits = d.compositionConflicts = 0;
    // An opaque OBJ image owns the entire row. Disable both background
    // windows and invalidate the old depth and lighting on this page.
    for (unsigned y=0; y<160; ++y) {
        frame.flags[y] = 0;
        frame.window[y] = {0,0,160,160,0x1010};
        lights.rows[y] = {{InvalidLightingGroup,0,0,0},{InvalidLightingGroup,0,0,0}};
        depth.rows[y] = {};
    }
    auto& player = foreground[playerSlot];
    player = w.actor(playerSlot);
    player.sector = gate.next;
    auto plan = w.spritePlan;
    plan.foreground = true;
    renderCode::actors();
    emitActors(level::runtime,w.camera,foreground,frame,lights,depth,page,w.spriteDiagnostics,false,plan);
    return true;
}
} // namespace shop
#endif
