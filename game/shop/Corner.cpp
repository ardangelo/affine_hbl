#ifdef SHOP_GAME
#include "Corner.hpp"
#include "game/render/Elbow.hpp"
#include "game/level/Reverse.hpp"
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
#ifndef SHOP_FOLDED
constexpr auto watch = play::stateNamed("watch"), reload = play::stateNamed("reload");
EWRAM_BSS ProjectedPoint sights[route::imageCount][3];
EWRAM_BSS bool visible[route::imageCount][3];
#endif
EWRAM_BSS turns::CurveView current{};

int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}
int mix(int a, int b, int fraction) {
    return a + (((b-a)*fraction+128)>>8);
}
#ifndef SHOP_FOLDED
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
#endif
}

#ifdef SHOP_FOLDED
Camera reversed(Camera c) {
    c.x = WorldX::fromRaw(-c.x.raw());
    c.z = MapCoord::fromRaw(-c.z.raw());
    return c;
}
Mobj reversed(Mobj m) {
    m.x = WorldX::fromRaw(-m.x.raw());
    m.z = MapCoord::fromRaw(-m.z.raw());
    // The renderer assigns a billboard on the door plane to the far
    // side. Physical ownership at equality is still the higher Z room.
    if (m.sector && -m.z.raw()==profile::ends[m.sector-1]) --m.sector;
    m.sector = reverseView::room(m.sector);
    m.facing = Angle{uint16_t(m.facing.raw()+32768)};
    return m;
}
Pool& reversedActors(World& w) {
    for (unsigned i=0; i<MaxMobjs; ++i)
        foreground[i] = w.actor(i).active ? reversed(w.actor(i)) : Mobj{};
    return foreground;
}
#endif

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
#ifdef SHOP_FOLDED
#ifdef SHOP_ELBOW
    turns::elbow::prepare();
#endif
    // Each cached pad has four views. In either direction the two
    // endpoint images share an eye, with a different visible straight.
    for (unsigned i=0; i<route::count; ++i) {
#ifdef SHOP_ELBOW
        if (!i) continue;
#endif
        const auto& p = route::paths[i];
        for (unsigned back=0; back<2; ++back) {
            reference->reverse = back;
            const int z = route::images[back ? p.exitImage : p.image].z;
            reference->z = MapCoord::fromRaw(back ? -z : z);
            for (unsigned side=0; side<2; ++side) {
                const unsigned image = 4*i+2*back+side
#ifdef SHOP_ELBOW
                    -4
#endif
                    ;
                reference->passage = int(i)+(back ? 1-int(side) : int(side))-1;
                if (reference->passage < 0) reference->passage = profile::gates;
                if (!turns::prepareImage(image,*reference)) return;
            }
        }
    }
    reference->reverse = false;
#else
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
#endif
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
#ifdef SHOP_FOLDED
    const auto& h = w.heading;
    if (!h.elapsed) return false;
    const int i = h.leg-int(h.backward);
    const auto& p = path::paths[i];
    const int sample = p.start + sdiv((p.end-p.start)*h.elapsed,h.duration);
    const auto eye = h.backward ? reversed(w.camera) : w.camera;
    if (!curveView(eye,sample,out)) return false;
    out.left ^= h.backward;
    out.image = 4*i+2*h.backward;
#ifdef SHOP_ELBOW
    if (i) out.image-=4;
#endif
    out.exitImage = out.image+1;
    return true;
#else
    const auto& p = w.actor(playerSlot);
    return curveView(w.camera,p.z.raw(),out,w.cameraRoute,p.y.raw());
#endif
}

bool targetVisible(World& w, int slot) {
#ifdef SHOP_FOLDED
    return !w.heading.elapsed && w.heading.leg==(slot ? 1 : 0);
#else
    turns::CurveView view;
    if (!prepared || !curveView(w,view)) return true;
    int x = 0, y = 0;
    // Allow for this tic's follow and aim adjustment at the frame edges.
    return guardImage(view,slot,x,y) >= 0 &&
           x >= 8 && x < 232 && y >= 8 && y < 152;
#endif
}

bool guardPoint(World& w, int slot, int& x, int& y) {
    const auto& actor = w.actor(slot);
    if (!actor.active) return false;
#ifdef SHOP_FOLDED
    if (w.heading.elapsed) return false;
    const auto eye = w.heading.backward ? reversed(w.camera) : w.camera;
    const auto target = w.heading.backward ? reversed(actor) : actor;
#else
    const auto& eye = w.camera;
    const auto& target = actor;
#endif
#ifndef SHOP_FOLDED
    if (w.diagnostics.reserved) return guardImage(current,slot,x,y) >= 0;
#endif
    ProjectedPoint point{};
    if (!projectWorldPoint(eye,target.x,target.y+MapCoord::fromRaw(targetHeight),
                           target.z,point)) return false;
    x = point.xQ8>>8;
    y = point.yQ8>>8;
    return true;
}

#ifdef SHOP_ELBOW
namespace {
namespace bend = turns::elbow;
bool insideBend(World& w) {
    const auto& h=w.heading;
    if (h.elapsed) return h.leg==int(h.backward);
    // Free placement probes can be outside the local corridor.
    const auto& p=w.actor(playerSlot);
    if (p.z.raw()<bend::path.start && p.x.raw()>bend::wall-movement.body.radius) return false;
    if (h.leg==0) return true;
    if (h.leg!=1) return false;
    return h.backward ? w.camera.z.raw()<secondExit-192 :
                        w.camera.z.raw()<gate.z-3*256;
}

// Follow the feet around the integrated KL2 track. The follow boom and
// shoulder rotate in the same local chart as the walls and billboards.
bend::View localEye(World& w, bool turning) {
    const auto& h=w.heading;
    const auto& p=w.actor(playerSlot);
    const auto& c=w.camera;
    const auto feet=bend::position(p.x.raw(),p.z.raw());
    int cs=h.leg ? 0 : 4096, sn=4096-cs;
    if (turning) {
        cs=h.backward ? current.sine : current.cosine;
        sn=h.backward ? current.cosine : current.sine;
    }
    const int shoulder=turning ? (h.backward ? -current.lateral : current.lateral) : c.x.raw();
    const int side=shoulder-p.x.raw();
    const int boom=p.z.raw()-c.z.raw();
    int x=feet.x+((side*cs-boom*sn+2048)>>12);
    int z=feet.z-((side*sn+boom*cs+2048)>>12);
    if (turning) {
        // Authored offset relative to the neutral four-unit operator path.
        const auto neutral=turns::turnEye(h.elapsed);
        const int a=current.right-neutral.right, b=current.forward-neutral.forward;
        x+=h.backward ? -b : a;
        z+=h.backward ? -a : b;
    }
    x=clamp(x,-bend::half+64,bend::wall+12*256);
    if (x>=bend::wall-64 && (z<bend::nearJamb+64 || z>bend::farJamb-64) &&
        p.z.raw()<gate.z) x=bend::wall-64;
    z=clamp(z,64,bend::endWall-64);
    return {x,z,h.backward ? -cs : cs,h.backward ? -sn : sn,
            turning ? current.height : c.y.raw(),
            turning ? current.focal : (c.projection.focalDistance+128)>>8,
            turning ? current.horizon : c.projection.horizon};
}
void transformActors(World& w,const bend::View& v,Camera& eye,SpritePlan::Cut* cuts) {
    eye.x=WorldX{};
    eye.z=MapCoord{};
    eye.reverse=false;
    eye.y=MapCoord::fromRaw(v.y);
    if (w.heading.elapsed) {
        auto& lens=eye.projection;
        const auto& p=path::paths[0];
        const int pitch=clamp(lens.pitch.raw(),p.pitch[0],p.pitch[1]);
        const int fov=clamp(lens.verticalFov.raw(),p.fov[0],p.fov[1]);
        if (pitch!=lens.pitch.raw()) lens.setPitch(SignedAngle{int16_t(pitch)});
        if (fov!=lens.verticalFov.raw()) lens.setVerticalFov(Angle{uint16_t(fov)});
    }
    for (int i=0;i<=playerSlot;++i) {
        auto& m=foreground[i];
        m=w.actor(i);
        if (!m.active) continue;
        const auto pt=i==playerSlot ? bend::position(m.x.raw(),m.z.raw()) :
                      i==0 ? bend::Point{m.x.raw(),m.z.raw()} :
                      bend::Point{bend::wall+m.z.raw()-gate.z,bend::center-m.x.raw()};
        const auto a=v.relative(pt);
        m.x=WorldX::fromRaw(a.x);
        m.z=MapCoord::fromRaw(a.z);
        m.sector=w.actor(playerSlot).sector;
        if (i==playerSlot) {
            m.facing=Angle{};
        } else if (a.z>0) {
            const int sx=120+sdiv(a.x*v.focal,a.z);
            cuts[i]=bend::opening(sx,i!=0);
            if (cuts[i].left>=cuts[i].right) m.active=false;
        }
    }
}
}
#endif

bool renderCorner(World& w, RenderFrame& frame, LightingFrame& lights, MapDepthFrame& depth,
                  ObjFrame& page) {
    if (!prepared) return false;
    const bool turning=curveView(w,current);
#ifdef SHOP_ELBOW
    const bool local=insideBend(w);
    if (!local && !turning) return false;
    bend::View view{};
    if (local) {
        view=localEye(w,turning);
        turns::beginBackdrop(page);
        bend::draw(view,page);
    }
#else
    if (!turning) return false;
#endif
#ifndef SHOP_FOLDED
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
#endif
#ifdef SHOP_ELBOW
    if (!local)
#endif
        turns::backdrop(current,*reference,page);
    page.root = w.actor(playerSlot).sector;
    for (auto& e : page.entrances) e = {};
    auto& d = w.diagnostics;
#ifdef SHOP_FOLDED
    d.reserved = w.heading.elapsed;
#else
    const auto& walk = route::routes[profile::forks ? w.cameraRoute : 0];
    d.reserved = w.actor(playerSlot).z.raw()-path::paths[walk.indices[0]].start;
#endif
    d.primaryHits = 160;
    d.secondaryHits = d.emptyRows = d.rejectedHits = d.compositionConflicts = 0;
    // An opaque OBJ image owns the entire row. Disable both background
    // windows and invalidate the old depth and lighting on this page.
    turns::clearBackdrop(frame,lights,depth);
    auto& player = foreground[playerSlot];
    player = w.actor(playerSlot);
    player.sector = page.root;
    auto plan = w.spritePlan;
    plan.foreground = true;
#ifdef SHOP_FOLDED
    for (int i=0;i<3;++i) foreground[i].active = false;
    auto eye = w.camera;
#ifdef SHOP_ELBOW
    SpritePlan::Cut cuts[playerSlot]{};
    if (local) {
        transformActors(w,view,eye,cuts);
        plan.cuts=cuts;
        plan.overlayCycles=elbowHudCycles;
    }
    else
#endif
    if (w.heading.backward) {
        eye = reversed(eye);
        player = reversed(player);
        page.root = player.sector;
    }
#else
    const auto& eye = w.camera;
#endif
    renderCode::actors();
    emitActors(level::runtime,eye,foreground,frame,lights,depth,page,w.spriteDiagnostics,false,plan);
    return true;
}
} // namespace shop
#endif
