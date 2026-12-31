#include "Follow.hpp"
#include "game/World.hpp"
#include "game/level/Level.hpp"
#include "math/division.hpp"
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
#include "game/shop/Folded.hpp"
#endif

namespace play {
namespace {
// Folded scenery can mask a subject through a doorway. Other profiles
// still require the entire line from the camera to be unobstructed.
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
constexpr bool clippedFollow=true;
#else
constexpr bool clippedFollow=false;
#endif
int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

void damp(int target, int& current, int& velocity, int gain, int limit, bool snap) {
    if (snap) { current = target; velocity = 0; return; }
    int delta = target-current;
    if (__builtin_abs(delta) <= 2 && __builtin_abs(velocity) <= 2) {
        current = target;
        velocity = 0;
        return;
    }
    velocity = (velocity*3 + delta*gain)/16;
    if (!velocity && delta) velocity = delta > 0 ? 1 : -1;
    current = clamp(current+velocity,target-limit,target+limit);
}

// Follow the incoming opening closest to the subject's height at a merge.
// A blocked ray is retried inside the subject's room.
void retreat(spatial::Point& eye, spatial::Point subject, const FollowConfig& cfg,
             [[maybe_unused]] unsigned rooms) {
    while (eye.z <= spatial::bounds(eye.sector).start) {
        const bsp::Opening* best = nullptr;
        int error = 0;
        for (const auto& g : level::runtime.openings) {
            if (g.next != eye.sector) continue;
            if constexpr (profile::forks)
                if (!(rooms & (1u<<level::linedefs[g.linedef].frontSector))) continue;
            int d = __builtin_abs(subject.y-clamp(subject.y,g.bottom,g.top));
            if (!best || d < error) { best = &g; error = d; }
        }
        if (!best) {
            eye.z = spatial::bounds(eye.sector).start + cfg.margin;
            break;
        }
        if ((clippedFollow ? eye.z==best->z : subject.z-best->z > cfg.minimum) &&
            (subject.x < best->left || subject.x > best->right)) {
            eye.z = best->z+1;
            break;
        }
        int pad = cfg.margin/2;
        eye.x = clamp(eye.x,best->left+pad,best->right-pad);
        eye.sector = level::runtime.linedefs[best->linedef].frontSector;
    }
}

bool position(spatial::Point& eye, spatial::Point target, int margin, int sign) {
    const auto& r = spatial::bounds(eye.sector);
    if (sign*(target.z-eye.z) <= 0 || eye.z < r.start || eye.z > r.end ||
        r.right-r.left < 2*margin) return false;
    auto h = spatial::sample(eye.sector,eye.z,eye.z);
    int low = h.floor+margin, high = h.ceiling-margin;
    for (const auto& g : level::runtime.openings) {
        if ((eye.sector == g.next || eye.sector == level::runtime.linedefs[g.linedef].frontSector) &&
            __builtin_abs(eye.z-g.z) < margin && target.y >= g.bottom && target.y <= g.top) {
            if (low < g.bottom+margin/2) low = g.bottom+margin/2;
            if (high > g.top-margin/2) high = g.top-margin/2;
        }
    }
    if (low > high) return false;
    eye.x = clamp(eye.x,r.left+margin,r.right-margin);
    eye.y = clamp(eye.y,low,high);
    if (clippedFollow && eye.sector!=target.sector) return true;
    return spatial::clearSegment(eye,target);
}
} // namespace

bool Follow::update(World& w, const Player& player, const Movement& move, const FollowConfig& cfg,
                    bool snap) {
    if (!player.bound || player.slot >= MaxMobjs || cfg.margin <= 0 || move.zoomTicks <= 0)
        return false;
    const auto& m = w.actor(player.slot);
    if (!m.active || m.sector >= profile::rooms) return false;
    const auto& a = cfg.normal;
    const auto& b = cfg.aim;
    auto blend = [&](int from, int to) {
        int delta = (to-from)*player.zoom;
        return from + (move.zoomTicks == 8 ? delta/8 : sdiv(delta,move.zoomTicks));
    };
    int gain = blend(a.gain,b.gain);
    damp(m.x.raw(),x,vx,gain,blend(a.lagX,b.lagX),snap);
    // Damp the focus, but check clearance against the actual subject.
    damp(m.z.raw()+cfg.focusOffsetZ,z,vz,gain,blend(a.lagZ,b.lagZ),snap);
    int support=player.ground;
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    support=turns::elbow::cameraGrade(m.x.raw(),m.z.raw(),support);
#endif
    damp(support+(m.y.raw()-player.ground)/4,y,vy,cfg.gainY,cfg.lagY,snap);
    int gap = blend(a.distance,b.distance);
    spatial::Point target{m.x.raw(),m.y.raw()+cfg.targetHeight,m.z.raw(),m.sector};
#if defined(SHOP_GAME) && defined(SHOP_FOLDED)
    const int sign = w.heading.backward ? -1 : 1;
#else
    constexpr int sign = 1;
#endif
    spatial::Point eye{x+sign*blend(a.shoulder,b.shoulder),y+blend(a.eye,b.eye),z-sign*gap,m.sector};
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    if (w.heading.sideways || (w.heading.leg==2 && m.x.raw()<-20*256)) {
        // On the outer flights the BSP lintel belongs to a different
        // storey. The shared panel sweep below the follow call handles
        // both the boom and the local tread clearance.
        if (w.heading.sideways) {
            eye.x=x-sign*gap;
            eye.z=z-sign*blend(a.shoulder,b.shoulder);
        }
        w.FollowView(WorldX::fromRaw(eye.x),MapCoord::fromRaw(eye.y),MapCoord::fromRaw(eye.z),
                     SignedAngle{int16_t(blend(a.pitch,b.pitch))},Angle{uint16_t(blend(a.fov,b.fov))},eye.sector);
        return true;
    }
#endif
    if (sign*(target.z-eye.z) < cfg.minimum) eye.z = target.z-sign*cfg.minimum;
    unsigned rooms = 0xffff;
#ifdef SHOP_GAME
    if constexpr (profile::forks) rooms = level::cameraPath::routes[w.cameraRoute].rooms;
#endif
#if defined(SHOP_GAME) && defined(SHOP_FOLDED)
    if (sign<0) {
        const auto& room = spatial::bounds(m.sector);
        if (eye.z >= room.end) {
            const int gate = level::sectors[m.sector].opening;
            if (gate == w.camera.passage && gate < profile::gates) {
                const auto& g = level::openings[gate];
                if (!clippedFollow && g.z-target.z > cfg.minimum && (target.x < g.left || target.x > g.right))
                    eye.z = g.z-1;
                else {
                    eye.sector = g.next;
                    eye.x = clamp(eye.x,g.left+cfg.margin,g.right-cfg.margin);
                }
            } else eye.z = room.end-cfg.margin;
        }
    } else
#endif
    retreat(eye,target,cfg,rooms);
    auto shortfall = [&] { return clamp(gap-sign*(target.z-eye.z),0,cfg.minimum); };
    eye.y += shortfall()/6;
    if (!position(eye,target,cfg.margin,sign)) {
        // A short room or obstructing ridge takes precedence over the
        // requested minimum. Collapse the shoulder and halve the boom.
        const auto& room = spatial::bounds(m.sector);
        int distance = (sign>0 ? target.z-room.start : room.end-target.z)-1;
        if (distance > gap) distance = gap;
        for (;;) {
            if (distance < ObjNearDepthQ8) return false;
            eye = {target.x,target.y,target.z-sign*distance,m.sector};
            if (position(eye,target,cfg.margin,sign)) break;
            distance /= 2;
        }
    }
    const SignedAngle pitch{int16_t(blend(a.pitch,b.pitch)-shortfall()*2)};
    const Angle fov{uint16_t(blend(a.fov,b.fov)+shortfall()*6)};
    w.FollowView(WorldX::fromRaw(eye.x),MapCoord::fromRaw(eye.y),MapCoord::fromRaw(eye.z),
                 pitch,fov,eye.sector);
    return true;
}
} // namespace play

// A moving view keeps diagnostic history. The boom already resolved its
// sector, including which route it took through a shared plane.
void World::FollowView(WorldX x, MapCoord y, MapCoord z, SignedAngle pitch, Angle fov,
                       bsp::SectorId sector) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    if (camera.projection.pitch != pitch) camera.projection.setPitch(pitch);
    if (camera.projection.verticalFov != fov) camera.projection.setVerticalFov(fov);
    if (sector != currentSector_) {
        const auto hash = stackHash(level::runtime,sector);
        if (hash != baselineStackHash_ && diagnostics.stackTransitions != 0xffffu)
            ++diagnostics.stackTransitions;
        currentSector_ = sector;
        baselineStackHash_ = hash;
    }
    diagnostics.currentSector = currentSector_;
    diagnostics.pitch = camera.projection.pitch.raw();
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
}
