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
namespace route = level::cameraPath;
#ifdef STAGE_CAMERA
namespace path = draft;
#else
namespace path = route;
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
EWRAM_BSS ProjectedPoint sights[route::imageCount][3];
EWRAM_BSS bool visible[route::imageCount][3];
EWRAM_BSS turns::CurveView current{};

int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}
int mix(int a, int b, int fraction) {
    return a + (((b-a)*fraction+128)>>8);
}
// A guard may be present in both source rooms of a local bend. Pick the
// visible projection nearest the optical axis for both the stamp and HUD.
int guardImage(const turns::CurveView& v, int slot, int& x, int& y) {
    int best = -1, distance = 241;
    for (unsigned side=0; side<2; ++side) {
        const auto image = side ? v.exitImage : v.image;
        int u, w;
        if (visible[image][slot] && turns::locate(v,side,*reference,sights[image][slot],u,w)
            && __builtin_abs(u-120) < distance) {
            distance = __builtin_abs(u-120);
            x = u;
            y = w;
            best = side;
        }
    }
    return best;
}
}

// Bake each distinct view once. A reversal or a jump across a join only
// changes the source pair, never the geometry or the follow state.
void prepareCorner() {
    if (prepared) return;
    turns::initialize();
    reference = new (storage) Camera{};
    reference->y = MapCoord::fromRaw(384);
    reference->projection.setVerticalFov(Angle{13653}); // 75 degrees
    reference->projection.setPitch(SignedAngle{-2731});
    play::SpawnMapThings(level::runtime,foreground);
    for (auto& actor : foreground) actor.active = false;
    for (unsigned image=0; image<route::imageCount; ++image) {
        const auto& anchor = route::images[image];
        reference->z = MapCoord::fromRaw(anchor.z);
        if constexpr (profile::forks) {
            auto h = spatial::sample(anchor.room,anchor.z,anchor.z);
            reference->y = MapCoord::fromRaw(h.floor+viewConfig.normal.eye);
            if (reference->y.raw() >= h.ceiling) return;
        }
        if (!turns::prepareImage(image,*reference)) return;
        for (int i : {1,2}) {
            auto& guard = foreground[i];
            if (guard.sector != anchor.room || guard.z <= reference->z) continue;
            guard.active = true;
            for (unsigned j=0; j<2; ++j) {
                play::SetMobjState(level::runtime,guard,j ? reload : watch);
                if (!turns::capturePose(image,2*(i-1)+j,*reference,foreground)) return;
            }
            guard.active = false;
            renderCode::actors();
            visible[image][i] = projectWorldPoint(*reference,guard.x,
                guard.y+MapCoord::fromRaw(targetHeight),guard.z,sights[image][i]);
        }
    }
    // Each stacked plane was baked relative to its own floor. Project
    // both with a common floor-relative offset, including at the merge.
    if constexpr (profile::forks) reference->y = MapCoord::fromRaw(viewConfig.normal.eye);
    prepared = true;
}

// Signed travel is sampled directly. A hold, reversal or missed refresh
// needs no special timeline state. Both rails include their two anchors.
bool curveView(const Camera& eye, int z, turns::CurveView& out, unsigned branch, int floor) {
    const auto& walk = route::routes[profile::forks ? branch : 0];
    auto id = [&](unsigned i) { return profile::forks ? unsigned(walk.indices[i]) : i; };
    unsigned pos = 0;
    while (pos < walk.size && z >= path::paths[id(pos)].end) ++pos;
    if (pos == walk.size) return false;
    const unsigned index = id(pos);
    const auto& p = path::paths[index];
    const int offset = z-p.start;
    if (offset < 0 || (!offset && (!pos || path::paths[id(pos-1)].end != z))) return false;
    const int i = offset>>5;
    int t = (offset&31)*8;
    // Preserve the zero tangent of the authored cubic between the last
    // two baked samples. Linear interpolation leaves a residual yaw step.
    if (!i) t = (t*t)>>8;
    else if (p.end-z <= 32) t = 256-(((256-t)*(256-t))>>8);
    // Ease each envelope into the intersection over the last/first unit.
    // Clamp the live eye only after mixing so neither side can exceed its bounds.
    const auto* neighbor = &p;
    int weight = 0;
    const bool entering = offset < 256;
    if constexpr (profile::forks) {
        if (entering) weight = 256-offset;
        else if (p.end-z < 256) weight = 256-(p.end-z);
    } else if (offset < 256 && pos && path::paths[id(pos-1)].end == p.start) {
        neighbor = &path::paths[id(pos-1)];
        weight = 256-offset;
    } else if (p.end-z < 256 && pos+1 < walk.size && path::paths[id(pos+1)].start == p.end) {
        neighbor = &path::paths[id(pos+1)];
        weight = 256-(p.end-z);
    }
    weight = (weight*weight*(768-2*weight)+32768)>>16;
    auto limit = [&](int value, int (route::Path::*field)[2]) {
        const auto& a = p.*field;
        const auto& b = neighbor->*field;
        int low = b[0], high = b[1];
        if constexpr (profile::forks) {
            if (!weight) return clamp(value,low,high);
            // Include siblings as well as the preceding/following bend.
            // The editor can change these limits without rebuilding.
            const auto image = entering ? p.image : p.exitImage;
            const int at = entering ? p.start : p.end;
            for (const auto& other : path::paths) {
                if ((other.image==image && other.start==at) ||
                    (other.exitImage==image && other.end==at)) {
                    const auto& range = other.*field;
                    if (low < range[0]) low = range[0];
                    if (high > range[1]) high = range[1];
                }
            }
        }
        return clamp(value, a[0] < low ? mix(a[0],low,weight) : a[0],
                     a[1] > high ? mix(a[1],high,weight) : a[1]);
    };
    const int x = limit(eye.x.raw(),&route::Path::lane);
    const int lane = udiv((x-p.lane[0])*256, p.lane[1]-p.lane[0]);
    auto sample = [&](int16_t path::Knot::*field) {
        const int left = mix(p.left[i].*field,p.left[i+1].*field,t);
        const int right = mix(p.right[i].*field,p.right[i+1].*field,t);
        return mix(left,right,lane);
    };
    // Apply the live lens, pitch and Handicam offsets within the authored
    // envelope. Never feed the warped eye back into collision or damping.
    auto lens = eye.projection;
    const int pitch = limit(lens.pitch.raw(),&route::Path::pitch);
    const int fov = limit(lens.verticalFov.raw(),&route::Path::fov);
    if (pitch != lens.pitch.raw()) lens.setPitch(SignedAngle{int16_t(pitch)});
    if (fov != lens.verticalFov.raw()) lens.setVerticalFov(Angle{uint16_t(fov)});
    out = {sample(&path::Knot::right), sample(&path::Knot::forward),
           sample(&path::Knot::cosine), sample(&path::Knot::sine), x,
           limit(eye.y.raw()-(profile::forks ? floor : 0),&route::Path::height),
           (lens.focalDistance+128)>>8, lens.horizon, p.mirror, index, p.image, p.exitImage};
    return true;
}

bool curveView(World& w, turns::CurveView& out) {
    const auto& p = w.actor(playerSlot);
    return curveView(w.camera,p.z.raw(),out,w.cameraRoute,p.y.raw());
}

bool targetVisible(World& w, int slot) {
    turns::CurveView view;
    if (!prepared || !curveView(w,view)) return true;
    int x = 0, y = 0;
    // Allow for this tic's follow and aim adjustment at the frame edges.
    return guardImage(view,slot,x,y) >= 0 &&
           x >= 8 && x < 232 && y >= 8 && y < 152;
}

bool guardPoint(World& w, int slot, int& x, int& y) {
    const auto& actor = w.actor(slot);
    if (!actor.active) return false;
    if (w.diagnostics.reserved)
        return guardImage(current,slot,x,y) >= 0;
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
    if (!prepared || !curveView(w,current)) return false;
    auto pose = [&](int id) -> unsigned {
        const auto& g = w.actor(id);
        return g.active ? 2*id-1 + (g.state == reload) : 0;
    };
    unsigned poses[2][2]{};
    for (int id : {1,2}) {
        int x = 0, y = 0;
        const int side = guardImage(current,id,x,y);
        if (side >= 0) poses[side][id-1] = pose(id);
    }
    for (unsigned side=0; side<2; ++side)
        turns::showPoses(side ? current.exitImage : current.image,poses[side][0],poses[side][1]);
    turns::backdrop(current,*reference,page);
    page.root = w.actor(playerSlot).sector;
    for (auto& e : page.entrances) e = {};
    auto& d = w.diagnostics;
    const auto& walk = route::routes[profile::forks ? w.cameraRoute : 0];
    d.reserved = z-path::paths[walk.indices[0]].start;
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
    player.sector = page.root;
    auto plan = w.spritePlan;
    plan.foreground = true;
    renderCode::actors();
    emitActors(level::runtime,w.camera,foreground,frame,lights,depth,page,w.spriteDiagnostics,false,plan);
    return true;
}
} // namespace shop
#endif
