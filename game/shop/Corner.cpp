#ifdef SHOP_GAME
#include "Corner.hpp"
#include "system/Optimize.hpp"
#include "register.hpp"
#include "game/render/Elbow.hpp"
#ifdef SHOP_ELBOW
#include "game/render/RoomLighting.hpp"
#include "game/render/Workspace.hpp"
namespace turns::elbow { EWRAM_BSS LaserView laserView; }
#endif
#include "game/level/Reverse.hpp"
#include "Encounter.hpp"
#include "Layout.hpp"
#include "game/play/PlayerAnimation.hpp"
#include "system/RenderCode.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"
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
#ifndef SHOP_ELBOW
alignas(Camera) EWRAM_BSS uint8_t storage[sizeof(Camera)];
EWRAM_BSS Camera* reference;
#endif
EWRAM_BSS Mobj foreground[MaxMobjs]{};
EWRAM_BSS bool prepared;
#ifndef SHOP_FOLDED
EWRAM_BSS ProjectedPoint sights[route::imageCount][3];
EWRAM_BSS bool visible[route::imageCount][3];
#endif
EWRAM_BSS turns::CurveView current{};
#ifdef SHOP_ELBOW
} // namespace
EWRAM_BSS turns::elbow::View displayed{};
namespace {
#endif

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

// Prepare turn state and any cached profile images once.
void prepareCorner() {
    if (prepared) return;
    turns::initialize();
#ifndef SHOP_ELBOW
    reference = new (storage) Camera{};
    reference->y = MapCoord::fromRaw(384);
    reference->projection.setVerticalFov(Angle{13653}); // 75 degrees
    reference->projection.setPitch(SignedAngle{-2731});
    play::SpawnMapThings(level::runtime,foreground);
    for (auto& actor : foreground) actor.active = false;
#ifdef SHOP_FOLDED
    // Each cached pad has four views. In either direction the two
    // endpoint images share an eye, with a different visible straight.
    for (unsigned i=0; i<route::count; ++i) {
        const auto& p = route::paths[i];
        for (unsigned back=0; back<2; ++back) {
            reference->reverse = back;
            const int z = route::images[back ? p.exitImage : p.image].z;
            reference->z = MapCoord::fromRaw(back ? -z : z);
            for (unsigned side=0; side<2; ++side) {
                const unsigned image = 4*i+2*back+side;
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
                play::SetMobjState(level::runtime,guard,guardPose(guard,j != 0));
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
#endif
    prepared = true;
}

// Signed travel is sampled directly. A hold, reversal or missed refresh
// needs no special timeline state. Both rails include their two anchors.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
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

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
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
    out.exitImage = out.image+1;
    return true;
#else
    const auto& p = w.actor(playerSlot);
    return curveView(w.camera,p.z.raw(),out,w.cameraRoute,p.y.raw());
#endif
}

bool targetVisible(World& w, int slot) {
#ifdef SHOP_FOLDED
#ifdef SHOP_ELBOW
    return !w.heading.elapsed && !w.heading.orbit && w.heading.leg==w.actor(slot).sector;
#else
    return !w.heading.elapsed && w.heading.leg==(slot ? 1 : 0);
#endif
#else
    turns::CurveView view;
    if (!prepared || !curveView(w,view)) return true;
    int x = 0, y = 0;
    // Allow for this tic's follow and aim adjustment at the frame edges.
    return guardImage(view,slot,x,y) >= 0 &&
           x >= 8 && x < 232 && y >= 8 && y < 152;
#endif
}

#ifdef SHOP_ELBOW
// The hit originates at a fixed floor point, even after a patrol moves.
// Rotate the runner-to-source vector with the final published eye basis.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
GBA_COLD_CODE void threatDirection(World& w,turns::elbow::Point source,int16_t& lateral,int16_t& forward) {
    const auto& p=w.actor(playerSlot);
    const auto feet=turns::elbow::position(w.heading.leg,p.x.raw(),p.z.raw());
    const int x=source.x-feet.x,z=source.z-feet.z;
    const int range=usqrt(x*x+z*z);
    if (!range) { lateral=0; forward=256; return; }
    lateral=sdiv((x*displayed.cosine-z*displayed.sine)>>4,range);
    forward=sdiv((x*displayed.sine+z*displayed.cosine)>>4,range);
}
// Keep guard markers and impact feedback on one copy of the projection.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"))) GBA_OPTIMIZE("Os")
#endif
__attribute__((noinline)) bool projectContact(turns::elbow::Contact point,int& x,int& y) {
    const auto p=displayed.relative({point.x,point.z});
    if (p.z<=ObjNearDepthQ8) return false;
    x=120+sdiv(p.x*displayed.focal,p.z);
    y=displayed.horizon+sdiv((displayed.y-point.y)*displayed.focal,p.z);
    return true;
}
#endif

bool guardPoint(World& w, int slot, int& x, int& y) {
    const auto& actor = w.actor(slot);
    if (!actor.active) return false;
#ifdef SHOP_FOLDED
    if (w.heading.elapsed) return false;
#ifdef SHOP_ELBOW
    const auto pt=turns::elbow::contact(actor.sector,actor.x.raw(),
                       actor.y.raw()+targetHeight-w.spritePlan.guardDrop[slot],actor.z.raw());
    return projectContact(pt,x,y);
#else
    const auto eye = w.heading.backward ? reversed(w.camera) : w.camera;
    const auto target = w.heading.backward ? reversed(actor) : actor;
#endif
#else
    const auto& eye = w.camera;
    const auto& target = actor;
#endif
#ifndef SHOP_FOLDED
    if (w.diagnostics.reserved) return guardImage(current,slot,x,y) >= 0;
#endif
#ifndef SHOP_ELBOW
    ProjectedPoint point{};
    if (!projectWorldPoint(eye,target.x,target.y+MapCoord::fromRaw(targetHeight),
                           target.z,point)) return false;
    x = point.xQ8>>8;
    y = point.yQ8>>8;
    return true;
#endif
}

#ifdef SHOP_ELBOW
namespace {
namespace bend = turns::elbow;
static_assert(bend::panelInset+ObjNearDepthQ8<movement.body.radius);
// Start from the constrained follow view on the nearer end of the arc.
// At broadside both constructions reduce to the same shoulder and boom.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb")))
#endif
GBA_OPTIMIZE("Os") __attribute__((noinline))
void orbitEye(bend::View& v,bend::Point feet,const World::Heading& h,int lane,int ground) {
    struct Key { int16_t c,s,blend; };
    // 0, 4, 14, 29, 48, 69, 90 degrees, reflected after the midpoint.
    static constexpr Key keys[]={
        {4096,0,0},{4086,286,18},{3974,991,66},{3582,1986,128},
        {2741,3044,190},{1468,3824,238},{0,4096,256}
    };
    static_assert(sizeof(keys)/sizeof(*keys)==orbitHalf+1);
    // Reflect around the midpoint. At that tic the settled basis has
    // already changed, so the remaining offset has the opposite sign.
    static constexpr Key quarter[]={
        {4096,0,0},{4073,431,38},{3863,1361,128},{3435,2231,218},{2896,2896,256}
    };
    const int half=h.halfTime();
    const bool exit=h.orbit>=half;
    const int t=exit ? 2*half-h.orbit : h.orbit;
    const auto k=half==orbitHalf ? keys[t] : quarter[t];
    const int sign=((h.pan<0)!=exit) ? -1 : 1;
    const int c=(v.cosine*k.c-v.sine*sign*k.s)>>12;
    const int s=(v.sine*k.c+v.cosine*sign*k.s)>>12;
    const auto old=v.relative(feet);
    // Keep the subject left of centre. Centre the pivot at the shelves
    // so the cutaway is only visible on the reverse side of the pan.
    const int shoulder=clamp(bend::stockEnd-feet.z-128,0,336);
    const int side=mix(-old.x,shoulder,k.blend);
    const int boom=mix(old.z,1120,k.blend);
    v.x=feet.x+((side*c-boom*s+2048)>>12);
    v.z=feet.z-((side*s+boom*c+2048)>>12);
    // Stop at the jamb if the eye crosses a closed part of a partition.
    // Only the Stockroom cutaway may extend beyond the outer walls.
    // Only the four samples nearest either straight can trail through
    // its entrance. At broadside keep the eye on the runner's side.
    const bool through=k.c>=2400;
    if ((feet.x<bend::wall)!=(v.x<bend::wall)) {
        if (h.leg!=1 || !through) v.x=bend::wall+(feet.x<bend::wall ? -64 : 64);
        else v.z=clamp(v.z,bend::nearJamb+64,bend::farJamb-64);
    }
    if (v.x<bend::wall) {
        v.x=clamp(v.x,64-bend::half,bend::wall-64);
        v.z=clamp(v.z,64,bend::endWall-64);
    } else {
        if ((feet.z<bend::north)!=(v.z<bend::north)) {
            if (h.leg==2 && through) v.x=clamp(v.x,bend::doorL+64,bend::doorR-64);
            else v.z=bend::north+(feet.z<bend::north ? -64 : 64);
        }
        if (v.z>=bend::north)
            v.x=clamp(v.x,bend::shutterCenter-bend::half+64,bend::east-64);
        else {
            v.x=clamp(v.x,bend::wall+64,bend::east-64);
            v.z=clamp(v.z,(v.x<bend::recess ? bend::aisle : bend::southWall)+64,bend::north-64);
        }
    }
    if (h.leg==2) {
        const int offset=bend::shutter.z-bend::north;
        // Orbit samples are render-only. Project them without advancing
        // the operator's recovery a second time.
        const int clearance=clamp((-s*bend::sideClearance)>>12,bend::panelInset,bend::sideClearance);
        const auto eye=bend::constrainBoom({lane,feet.z+offset},{v.x-bend::shutterCenter,v.z+offset},
                                           clearance,ground+targetHeight);
        v.x=bend::shutterCenter+eye.x;
        v.z=eye.z-offset;
    }
    v.cosine=c;
    v.sine=s;
    v.y=mix(v.y,ground+1264,k.blend);
    v.focal=mix(v.focal,111,k.blend);
    v.horizon=mix(v.horizon,22,k.blend);
    const int d=v.relative(feet).z;
    if (d+2<boom) {
        const int limit=(d*27+128)>>8;
        v.focal=clamp(v.focal,80,limit<80 ? 80 : limit);
        v.horizon=clamp(v.horizon,-32,150-sdiv((v.y-ground)*v.focal,d>768 ? d : 768));
    }
    v.doubled=true;
}

// A runner backed up against a partition still needs three units of
// depth for the foreground art. As at the end wall, only the drawing
// eye extends through the obstruction. Keep the real boom and all
// ballistic traces on the playable side of the wall.
GBA_OPTIMIZE("Os")
void cutaway(bend::View& v,bend::Point feet,int depth,bool panels) {
    const int extend=viewConfig.minimum-depth;
    const int side=v.relative(feet).x;
    const int adjust=side-clamp(side,-512,512);
    v.x+=((adjust*v.cosine-extend*v.sine+2048)>>12);
    v.z-=((adjust*v.sine+extend*v.cosine+2048)>>12);
    if (!panels) return;
    constexpr int offset=bend::north-bend::shutter.z;
    for (const auto& b:bend::panels()) {
        if (v.z<offset+b.z0 && feet.z<offset+b.z0) break;
        if (v.z>offset+b.z1 && feet.z>offset+b.z1) continue;
        const int lo=bend::shutterCenter+b.x0, hi=bend::shutterCenter+b.x1;
        if ((v.x<lo && feet.x<lo) || (v.x>hi && feet.x>hi)) continue;
        v.cutaway|=1u<<(&b-bend::panels());
    }
}

// Rotate the follow boom about the same point used for the billboard.
// At the arch, release the constrained shoulder over the authored yaw.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
bend::View localEye(World& w, bool turning) {
    const auto& h=w.heading;
    const auto& p=w.actor(playerSlot);
    const auto& c=w.camera;
    const auto feet=bend::position(h.leg,p.x.raw(),p.z.raw());
    int cs=h.leg==1 ? 0 : 4096, sn=4096-cs;
    if (turning) {
        const bool fromEast=h.leg==1;
        cs=fromEast ? current.sine : current.cosine;
        sn=fromEast ? current.cosine : current.sine;
    }
    int side=c.x.raw()-p.x.raw();
    if (turning) {
        const int inset=current.index ?
            clamp(side,feet.z-bend::north+64,feet.z-bend::southWall-64) :
            clamp(side,-bend::half+256-feet.x,bend::wall-256-feet.x);
        const int exit=current.index || (!h.backward && feet.x<bend::wall) ? side :
            clamp(side,feet.z-bend::farJamb+64,feet.z-bend::nearJamb-64);
        // Distribute the shoulder change over the entire pan, including
        // the slow first and last degrees of the eased yaw curve.
        const int t=udiv(h.elapsed*256,h.duration);
        side=mix(inset,exit,h.backward ? 256-t : t);
    }
    const int boom=p.z.raw()-c.z.raw();
    int x=feet.x+((side*cs-boom*sn+2048)>>12);
    int z=feet.z-((side*sn+boom*cs+2048)>>12);
    // The boom may extend through either opening, but never through
    // the adjoining solid panel. Keep an inset for grazing rays.
    if (!h.leg || (h.leg==1 && p.z.raw()<gate.z)) {
        x=clamp(x,-bend::half+64,bend::wall+6*256);
        if (h.leg && !turning && x>=bend::wall-256)
            z=clamp(z,bend::nearJamb+64,bend::farJamb-64);
        if (!h.leg || z<bend::nearJamb+64 || z>bend::farJamb-64)
            x=clamp(x,-bend::half+64,bend::wall-256);
        z=clamp(z,64,bend::endWall-64);
    } else if (h.leg==1) {
        if ((x<bend::wall) != (p.z.raw()<gate.z) ||
            (x<bend::wall && p.z.raw()>=bend::path.end))
            z=clamp(z,bend::nearJamb+64,bend::farJamb-64);
        const bool door=__builtin_abs(x-bend::shutterCenter)<bend::shutter.right;
        const bool arch=z>=bend::nearJamb && z<bend::farJamb;
        x=clamp(x,arch || x<bend::wall ? -bend::half+64 : bend::wall+32,bend::east-64);
        const int edge=x<bend::recess+64 ? bend::aisle : bend::southWall;
        z=clamp(z,edge+64,door ? bend::stockEnd-64 : bend::north-64);
    } else {
        x=clamp(x,bend::shutterCenter-bend::half+64,bend::shutterCenter+bend::half-64);
        // Cut away the wall behind a reversed view. Only the drawing
        // eye extends past it, so the runner stays in frame at contact.
        if (h.backward && p.z.raw()>stockFocus && z<feet.z+viewConfig.minimum)
            z=feet.z+viewConfig.minimum;
        // A diagonal sprint may leave the aperture before the shoulder
        // catches up. Bring the drawing eye inside the Stockroom as soon
        // as there is enough space to frame the runner beside the jamb.
        if (!h.backward && z<=bend::north && p.z.raw()>=bend::shutter.z+viewConfig.minimum &&
            __builtin_abs(p.x.raw())>=bend::shutter.right) z=bend::north+32;
        if ((z<bend::north) != (p.z.raw()<bend::shutter.z))
            x=clamp(x,bend::shutterCenter-bend::shutter.right+64,bend::shutterCenter+bend::shutter.right-64);
    }
    bend::View view{x,z,h.backward ? -cs : cs,h.backward ? -sn : sn,
            turning ? current.height : c.y.raw(),
            turning ? current.focal : (c.projection.focalDistance+128)>>8,
            turning ? current.horizon : c.projection.horizon};
    if (h.sideways) {
        // Follow::update tracks the damped focus in the route chart.
        // The drawing boom can extend past an outer wall at a dead end.
        view.cosine=h.leg==1 ? (h.backward ? 4096 : -4096) : 0;
        view.sine=h.leg==1 ? 0 : (h.backward ? -4096 : 4096);
        auto eye=bend::position(h.leg,c.x.raw(),c.z.raw());
        if (h.leg==2)
            eye.z=feet.z<bend::north ? clamp(eye.z,bend::south+64,bend::north-64)
                                    : clamp(eye.z,bend::north+64,bend::stockEnd-64);
        else if (h.leg==1) {
            eye.x=clamp(eye.x,feet.x<bend::wall ? -bend::half+64 : bend::wall+64,
                         feet.x<bend::wall ? bend::wall-64 : bend::east-64);
        } else eye.z=clamp(eye.z,64,bend::endWall-64);
        // Shorten the east-facing boom over the west return. Ease in
        // along the approach so the counter never fills the foreground.
        if (!h.leg && !h.backward) {
            const int approach=clamp(bend::counterZ-feet.z,0,bend::half);
            const int stop=bend::counterX-512-approach;
            if (eye.x<stop) eye.x=stop;
        }
        view.x=eye.x;
        view.z=eye.z;
    }
    // Pull back optically at the rear stop. Preserve the aim close-up,
    // but leave a strip of floor under standing feet at normal zoom.
    int framing=view.relative(feet).z;
    // Frame the eased focus, but project the runner at the actual feet.
    if (h.leg==2 && !h.backward && !h.sideways) framing-=stockOverrun(p.z.raw());
    const int distance=clamp(framing,768,2048);
    const int limit=(distance*(27+3*w.spritePlan.zoom)+128)>>8;
    if (view.focal>limit) view.focal=limit;
    const int ground=h.leg==2 ? p.y.raw()-w.spritePlan.airborneLiftQ8 : gate.bottom;
    // The glass vault opens to the skyline. Widen the lens gradually
    // at the arcade exit while keeping the runner's feet on screen.
    if (bend::bank==bend::Street && !w.spritePlan.zoom) {
        view.focal-=view.focal>>3;
        view.horizon+=12;
    }
    const int horizon=150+14*w.spritePlan.zoom-sdiv((view.y-ground)*view.focal,distance);
    if (view.horizon>horizon) view.horizon=horizon;
    view.doubled=turning;
    if (h.orbit) orbitEye(view,feet,h,p.x.raw(),ground);
    // A half-unit body fits against the shutter, but the billboard
    // spans more than one unit. Ease the terminal cutaway around the
    // corner as the view turns parallel to the last wall.
    if (h.leg==2 && view.sine) {
        const int inset=clamp(feet.z+768-bend::stockEnd,0,640);
        view.endInset=(inset*__builtin_abs(view.sine))>>12;
    }
    const bool panels=h.leg==2 && p.z.raw()>=bend::panels()[0].z0-6*256;
    // A stair recess has two solid walls in view at once. Keep the
    // constrained eye for scenery and sights, even on a short boom.
    view.climbing=panels && !bend::bank && bend::kitchen::inside(p.x.raw(),p.z.raw());
    const auto offset=view.relative(feet);
    const bool extend=!view.climbing && offset.z<viewConfig.minimum;
    if (extend) cutaway(view,feet,offset.z,panels);
    if (extend || (h.sideways && !h.orbit)) {
        // A cutaway eye looks back into the subject's room. Keep
        // the raster in that room if the boom extended past a wall.
        if ((view.x<bend::wall)!=(feet.x<bend::wall) ||
            (feet.x>=bend::wall && (view.z<bend::north)!=(feet.z<bend::north)))
            view.cutRoom=feet.x<bend::wall ? 1 : feet.z<bend::north ? 2 : 3;
    }
    return view;
}
#ifdef SHOP_TEAM
constexpr int lastActor=KaneSlot;
#else
constexpr int lastActor=playerSlot;
#endif
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
void transformActors(World& w,const bend::View& v,Camera& eye,uint8_t* edges,uint8_t* banks) {
    eye.x=WorldX{};
    eye.z=MapCoord{};
    eye.reverse=false;
    eye.y=MapCoord::fromRaw(v.y);
    eye.projection.forwardY=0;
    eye.projection.forwardZ=1<<18;
    eye.projection.focalDistance=v.focal*256;
    eye.projection.horizon=v.horizon;
    for (int i=0;i<=lastActor;++i) {
        auto& m=foreground[i];
        m=w.actor(i);
        if (!m.active) continue;
        const auto pt=bend::position(i==playerSlot ? w.heading.leg : m.sector,m.x.raw(),m.z.raw());
        auto a=v.relative(pt);
        if (i!=playerSlot) {
            // Only clip the camera copy. Leave the live body in the simulation.
            if (a.z<2*256) { m.active=false; continue; }
            m.y-=MapCoord::fromRaw(w.spritePlan.guardDrop[i]);
            if (w.heading.backward) m.facing=Angle{uint16_t(m.facing.raw()+32768)};
        } else if (v.climbing && a.z<viewConfig.minimum) {
            // Frame just the foreground pose at the normal near limit.
            // Occlusion still uses the runner's actual distance.
            a.z=viewConfig.minimum;
            a.x=clamp(a.x,-512,512);
        }
        banks[i]=bend::light::actor(pt.x,pt.z,a.z);
        m.x=WorldX::fromRaw(a.x);
        m.z=MapCoord::fromRaw(a.z);
        // Only deliberate motion and recoil move the player's silhouette.
        const auto& pose=w.spritePlan;
        if (i==playerSlot && pose.raise) {
            const int lift=pose.raise<8 ? (8-pose.raise)*12 : 0;
            // All close crops share the same sighting eye at the hinge.
            m.x+=WorldX::fromRaw(pose.shoulderQ8+pose.yaw/16);
            m.y+=MapCoord::fromRaw(pose.pitch/12-lift);
        }
        m.sector=w.actor(playerSlot).sector;
        if (i!=playerSlot && a.z>0) {
            // Only Stock can look back through the shutter at a vault rail.
            edges[i]=bend::bank==bend::Stock ? bend::counterEdge(v,a.z) : 0;
        }
    }
}
}

// The torso turns toward the exit before the camera catches up.
// Classify the actual ray from the runner to the clipped eye, measured
// against the runner's right and rear axes in the folded room.
#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),noinline)) GBA_OPTIMIZE("Os")
#endif
unsigned runnerView(World& w) {
    const auto& h=w.heading;
    if (h.elapsed && h.duration!=10) return 0;
    if (!h.elapsed && !h.body && !h.orbit) {
        if (w.spritePlan.raise) return 0;
        // Forward travel converges on screen centre. Use the already
        // framed feet, including a constrained or shortened camera boom.
        const auto& actor=foreground[playerSlot];
        const int lateral=actor.x.raw()*8, depth=actor.z.raw();
        if (lateral>depth) return 1;
        if (lateral<-depth) return 0;
        // Hold the displayed quarter against Handicam sway. A sprint
        // can go straight through centre before taking the other side.
        const unsigned last=w.spritePlan.runnerView;
        if (
#ifdef SHOP_TEAM
            w.spritePlan.sprinting ||
#endif
            actor.state==play::stateNamed("runL") || actor.state==play::stateNamed("runR")) {
            if ((last==1 && lateral>0) || (last==0 && lateral<0)) return last;
            return 3;
        }
        return last==1;
    }
    // Sine and cosine of body yaw in Q8, including the early shoulder lead.
    constexpr int16_t side[]={0,83,168,228,250,255,256,256,256,256};
    constexpr int16_t ahead[]={256,242,193,116,53,18,0,0,0,0};
    const int dir=h.backward ? -1 : 1;
    const auto& sine=h.sine;
    const int a=dir*(h.elapsed ? ahead[h.elapsed] : sine[(h.body+4)&15]);
    const int b=h.elapsed ? side[h.elapsed]*(path::paths[h.leg-int(h.backward)].mirror ? -1 : 1)
                          : dir*sine[h.body];
    const int dx=h.sideways ? a : b, dz=h.sideways ? -b : a;
    const int fx=h.leg==1 ? dz : dx, fz=h.leg==1 ? -dx : dz;
    const auto& p=w.actor(playerSlot);
    const auto feet=bend::position(h.leg,p.x.raw(),p.z.raw());
    int x=displayed.x-feet.x,z=displayed.z-feet.z;
    if (displayed.climbing) {
        // Choose the pose from the same depth as its foreground image.
        // At the landing the true boom can be shorter than the shoulder.
        const int extra=viewConfig.minimum-displayed.relative(feet).z;
        if (extra>0) {
            x-=(extra*displayed.sine+2048)>>12;
            z-=(extra*displayed.cosine+2048)>>12;
        }
    }
    const int right=x*fz-z*fx, rear=-x*fx-z*fz;
    if (!h.elapsed) {
        // Rear quarters use the original and turn sheets. The remaining
        // rows follow the actual eye clockwise around the runner.
        const int lateral=__builtin_abs(right);
        if (rear<0) {
            if (lateral>-rear) return right>0 ? 4 : 7;
            return right>0 ? 5 : 6;
        }
        if (lateral>rear) return right>0 ? 2 : 8;
    }
    if (right*4 < -rear) return 1;
    if (right*5 < rear) {
        constexpr auto l=play::stateNamed("runL"), r=play::stateNamed("runR");
        if (
#ifdef SHOP_TEAM
            w.spritePlan.sprinting ||
#endif
            p.state==l || p.state==r) return 3;
        return right<0 ? 1 : 0;
    }
    return right*10>rear*9 ? 2 : 0;
}
#endif

bool renderCorner(World& w, RenderFrame& frame, LightingFrame& lights, MapDepthFrame& depth,
                  ObjFrame& page, [[maybe_unused]] bool contacts) {
    if (!prepared) return false;
    const bool turning=curveView(w,current);
#ifdef SHOP_ELBOW
    const auto& view=displayed=localEye(w,turning);
    auto& sight=w.spritePlan;
    sight.sightX=sight.sightY=-256;
    if (sight.sightActive) {
        int x,y;
        if (projectContact({sight.hitX,sight.hitY,sight.hitZ},x,y)) {
            sight.sightX=x;
            sight.sightY=y;
        }
    }
    turns::beginBackdrop(page);
    const auto& p=w.actor(playerSlot);
    const auto feet=bend::position(w.heading.leg,p.x.raw(),p.z.raw());
    bend::draw(view,view.relative(feet).z,page,frame,lights,depth,sight.vendorHiding);
#else
    if (!turning) return false;
#endif
#ifndef SHOP_FOLDED
    auto pose = [&](int id) -> unsigned {
        const auto& g = w.actor(id);
        return g.active ? 2*id-1 + (g.state == guardPose(g,true)) : 0;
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
#ifndef SHOP_ELBOW
    turns::backdrop(current,*reference,page);
#endif
    page.root = w.actor(playerSlot).sector;
    for (auto& e : page.entrances) e = {};
    auto& d = w.diagnostics;
#ifdef SHOP_FOLDED
#ifdef SHOP_ELBOW
    d.reserved = w.heading.orbit;
#else
    d.reserved = w.heading.elapsed;
#endif
#else
    const auto& walk = route::routes[profile::forks ? w.cameraRoute : 0];
    d.reserved = w.actor(playerSlot).z.raw()-path::paths[walk.indices[0]].start;
#endif
    d.primaryHits = 160;
    d.secondaryHits = d.emptyRows = d.rejectedHits = d.compositionConflicts = 0;
#ifndef SHOP_ELBOW
    turns::clearBackdrop(frame,lights,depth);
#endif
    auto& player = foreground[playerSlot];
    player = w.actor(playerSlot);
    player.sector = page.root;
    auto plan = w.spritePlan;
    plan.foreground = true;
#ifdef SHOP_FOLDED
    for (int i=0;i<3;++i) foreground[i].active = false;
    auto eye = w.camera;
#ifdef SHOP_ELBOW
    uint8_t edges[lastActor+1]{};
    uint8_t banks[lastActor+1]{};
    transformActors(w,view,eye,edges,banks);
#ifdef SHOP_TEAM
    // Hold the load on the ground. The extended legs on release reach
    // below the old tuck, so begin the visual descent as the palm lifts.
    if (plan.scene==SpritePlan::vaultLoad)
        player.y=MapCoord::fromRaw(bend::floorY);
    if (plan.scene==SpritePlan::vaultPlant+3 || plan.scene==SpritePlan::vaultLand) {
        constexpr int height[]={11,10,8,6,4,1,0};
        const int lift=(bend::railY-bend::floorY)*height[plan.vaultTic-13];
        player.y=MapCoord::fromRaw(bend::floorY+(lift>>4));
    }
    const auto& ally=w.actor(KaneSlot);
    if (foreground[KaneSlot].active) {
        if (plan.kaneAction==5 || plan.kaneAction==6) {
            int x,y;
            if (projectContact({plan.partnerX,plan.partnerY,plan.partnerZ},x,y)) {
                plan.partnerSight=true;
                plan.partnerAimX=clamp(x,-512,752);
                plan.partnerAimY=clamp(y,-512,672);
            }
        }
        const auto pt=bend::position(ally.sector,ally.x.raw(),ally.z.raw());
        const auto rear=cordicAtan2(pt.x-view.x,pt.z-view.z);
        const unsigned facing=ally.facing.raw()+(ally.sector==1 ? 16384 : 0);
        // WALK_ANGLES, measured about the actor from the rear.
        constexpr uint8_t columns[]={0,2,3,4,5,6,7,1};
        plan.kaneView=columns[((facing-rear.raw())&65535)>>13];
        w.spritePlan.kaneView=plan.kaneView;
    }
#endif
    plan.runnerView=runnerView(w);
    w.spritePlan.runnerView=plan.runnerView; // Per-world presentation history.
    plan.roomBanks=banks;
    plan.contacts=contacts;
    plan.doubleContacts=view.doubled;
    plan.counterEdges=edges;
    plan.overlayCycles=elbowHudCycles;
#else
    if (w.heading.backward) {
        eye = reversed(eye);
        player = reversed(player);
        page.root = player.sector;
    }
#endif
#else
    const auto& eye = w.camera;
#endif
    renderCode::actors();
    emitActors(level::runtime,eye,foreground,frame,lights,depth,page,w.spriteDiagnostics,false,plan);
#ifdef SHOP_ELBOW
    if (view.doubled) {
        // Align the complete actor prefix before the native HUD is added.
        // Masking only the low position bits preserves matrix indices.
        for (int i=0;i<page.actorCount;++i) {
            auto& o=page.oam[i];
            o.attr0=(o.attr0&~1u)|tonc::ObjMosaic::mask;
            o.attr1&=~1u;
        }
    }
#ifndef SYS_GBA
    if (plan.sightActive)
        __builtin_memcpy(bend::laserView.rays,page.portal.words,sizeof(bend::laserView.rays));
#endif
    bend::finishActors(page,w.spriteDiagnostics,plan,view,foreground,p);
    if (plan.sightActive) {
        // Runner repair tiles were inserted immediately after its billboard.
        auto& sightView=bend::laserView;
        sightView.planes=&depth;
        sightView.hand=player.z.raw();
        // Only Stock needs the perspective clamp across deep treads.
        // Street and Hall store the actual silhouette edge in each ray.
        sightView.railScale=bend::bank==bend::Stock ? ((view.y-bend::railY)*view.focal)>>8 : 0;
        sightView.count=w.spriteDiagnostics.admittedObjects;
        const auto* actors=workspace::storage.actors.admitted;
        unsigned extra=0;
        for (int i=0;i<sightView.count;++i) {
            const auto id=actors[i].id;
            if (id==playerSlot) extra=page.actorCount-actors[sightView.count-1].end;
            sightView.layers[i]={int16_t(foreground[id].z.raw()),uint8_t(actors[i].end+extra),uint8_t(id)};
        }
    }
#endif
    return true;
}
} // namespace shop
#endif
