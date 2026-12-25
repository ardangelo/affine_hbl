// Private pipe to Blender. Free inspection uses the viewer's C++ entry point.
#include "game/World.hpp"
#include <cstdio>
#include <initializer_list>
#ifdef SHOP_GAME
#include "game/shop/Corner.hpp"
#include "game/render/Elbow.hpp"
#include "game/shop/Encounter.hpp"
#include "game/shop/Layout.hpp"
#include "game/render/SoftwareRenderer.hpp"
#endif

extern "C" uintptr_t renderPreview(int32_t, int32_t, int32_t, int16_t, uint16_t, int);
extern "C" uint32_t previewProfileHash();
extern "C" uintptr_t previewDiagnosticsAddress();
extern "C" uintptr_t previewSpriteDiagnosticsAddress();

namespace {
struct Report {
    int sector, rejected, conflicts, admitted, dropped, pitch, fov;
    int tic, duration, runnerX, runnerZ, eyeX, eyeY, eyeZ;
    int runnerRoom, turning, heading, mirror, right, forward, cosine, sine, lateral, height, horizon;
    void inspect(const RendererDiagnostics& d, const SpriteDiagnostics& s) {
        sector = d.currentSector;
        rejected = d.rejectedHits;
        conflicts = d.compositionConflicts;
        admitted = s.admittedObjects;
        dropped = s.droppedObjects;
        pitch = d.pitch;
        fov = d.verticalFov;
    }
};
static_assert(sizeof(Report) == 25*sizeof(int32_t));

#ifdef SHOP_GAME
// The editor sends the same baked Q8/Q12 values as the map compiler.
// Geometry changes (including either room anchor) always require a new worker.
bool readSegment(unsigned index) {
    auto& path = shop::draft::paths[index];
    auto& rails = shop::draft::rails[index];
    path = level::cameraPath::paths[index];
    path.left = rails[0];
    path.right = rails[1];
    int mirror;
    if (std::scanf("%d%d%d",&path.start,&path.end,&mirror) != 3) return false;
    path.mirror = mirror;
    const int span = path.end-path.start;
    if (span < 512 || span > 4096 || span%32) return false;
    for (auto pair : {path.lane,path.height,path.pitch,path.fov})
        if (std::scanf("%d%d",pair,pair+1) != 2 || pair[0] >= pair[1]) return false;
    for (auto& rail : rails) {
        for (int i=0; i<=span/32; ++i) {
            auto& p = rail[i];
            if (std::scanf("%hd%hd%hd%hd",&p.right,&p.forward,&p.cosine,&p.sine) != 4) return false;
        }
    }
    return true;
}

bool readCurve() {
    for (unsigned i=0; i<shop::draft::count; ++i)
        if (!readSegment(i)) return false;
    return true;
}

// Reconstruct the same run-up for every seek. This preserves stride, zoom,
// follow damping and Handicam history when dragging the slider backwards.
const void* crossing(Report& r, int x, int progress, int gait, int handheld, int reverse, int effect, unsigned branch, unsigned selected) {
    using namespace shop;
    namespace path = shop::draft;
    static World world;
    static RenderFrame frame;
    static LightingFrame lights;
    static MapDepthFrame depth;
    static ObjFrame page;
    static PaletteFrame palette;
    static uint32_t pixels[240*160];
    prepareCorner();
    Status s{};
    namespace track = level::cameraPath;
    if (branch >= sizeof(track::routes)/sizeof(track::routes[0])) return nullptr;
    const auto& walk = track::routes[branch];
    auto curve = [&](unsigned i) -> const auto& { return path::paths[walk.indices[i]]; };
    unsigned lo = 0;
    while (lo < walk.size && walk.indices[lo] != selected) ++lo;
    if (lo == walk.size) return nullptr;
    unsigned hi = lo;
    while (lo && curve(lo-1).end == curve(lo).start) --lo;
    while (hi+1 < walk.size && curve(hi).end == curve(hi+1).start) ++hi;
    const auto& first = curve(lo);
    const auto& last = curve(hi);
#ifdef SHOP_FOLDED
    s.reset(world,true);
    world.heading.leg = int(selected)+reverse;
    world.heading.backward = reverse;
    world.camera.reverse = reverse;
    world.camera.passage = world.heading.leg ? world.heading.leg-1 : profile::gates;
#else
    s.reset(world,profile::forks);
#endif
    world.cameraRoute = branch;
    auto& p = world.actor(playerSlot);
    const int begin = first.start, end = last.end;
    int start = reverse ? end : begin;
#ifdef SHOP_ELBOW
    {
        start=turns::elbow::trigger(selected,reverse);
        if (!turns::elbow::inLane(selected+reverse,x,start,movement.body.radius)) return nullptr;
        const int pace=gait==2 ? movement.aim : gait==1 ? movement.sprint : movement.walk;
        start+=(reverse ? 1 : -1)*pace*8;
    }
#endif
    p.x = WorldX::fromRaw(x);
    p.z = MapCoord::fromRaw(start);
#ifdef SHOP_FOLDED
    p.sector = track::images[first.image].room;
#else
    p.sector = track::images[reverse ? last.exitImage : first.image].room;
#endif
    p.y = MapCoord::fromRaw(spatial::sample(p.sector,start,start).floor);
    if (!s.runner.bind(world,playerSlot,movement)) return nullptr;
    if constexpr (profile::forks) {
        // A clip can start halfway up a lift. Seed the follow spring on
        // the same support the Free Run controller will use at this Z.
        spatial::Point feet{x,p.y.raw(),start,p.sector};
        if (!spatial::previewStep(feet,movement.body,0,0,walk.rooms)) return nullptr;
        p.y = MapCoord::fromRaw(feet.y);
        s.runner.ground = feet.y;
    }
    play::RemoveMobj(world.actor(0));
    s.enemies[0].health = 0;
    s.phase = p.sector ? Gallery : Crossing;
    // Keep actors in their normal watch pose. Avoid combat interrupting the study.
    s.enemies[1].untilShot = s.enemies[2].untilShot = 1000;
#ifdef SHOP_FOLDED
    unsigned keys = Push | (handheld ? HandCam : 0);
    r.duration = track::pads[selected].ticks;
#else
    unsigned keys = (reverse ? Back : Push) | (handheld ? HandCam : 0);
    const int speed = gait == 2 ? movement.aim : gait == 1 ? movement.sprint : movement.walk;
    r.duration = (end-begin+speed-1)/speed;
#endif
    if (gait == 1) keys |= Sprint;
    if (gait == 2) keys |= Aim;
    r.tic = (progress*r.duration+5000)/10000;
    if (!s.follow(world,keys,true)) return nullptr;
    s.animate(world);
#ifdef SHOP_ELBOW
    // Rebuild the approach, including the shoulder spring and aim zoom.
    // The moving bend commits four strides before the trigger line.
    const int runup = r.duration==10 ? 4 : 8;
    for (int i=0;i<runup;++i) s.advance(world,keys);
#endif
    for (int i=1; i<=r.tic; ++i) {
        if (i == r.duration/2) {
            if (effect == 1) s.recoil = 5;
            if (effect == 2) { s.hurt = 11; s.handicam.hitSide = 1; }
            if (effect == 3) s.reload = reloadTime+1;
        }
#ifdef SHOP_FOLDED
        s.advance(world,keys);
        if (i==1 && !world.heading.elapsed) return nullptr;
#else
        const auto before = p.z;
        s.advance(world,keys);
        if (p.z == before) return nullptr;
#endif
    }
    world.Render(frame,lights,depth,&page);
    buildLightingOutput(lights,palette);
    renderSoftwareFrame(frame,palette,page,pixels);
    r.inspect(world.diagnostics,world.spriteDiagnostics);
    r.runnerRoom = p.sector;
    r.runnerX = p.x.raw();
    r.runnerZ = p.z.raw();
    r.eyeX = world.camera.x.raw();
    r.eyeY = world.camera.y.raw();
    r.eyeZ = world.camera.z.raw();
    r.horizon = world.camera.projection.horizon;
#ifdef SHOP_FOLDED
    r.heading = reverse ? 180 : 0;
    for (int j=0;j<world.heading.leg;++j)
        r.heading += curve(j).mirror ? -90 : 90;
#else
    for (unsigned i=0; i<walk.size; ++i) {
        const auto& segment = path::paths[walk.indices[i]];
        if (r.runnerZ >= segment.end) r.heading += segment.mirror ? -90 : 90;
    }
#endif
    turns::CurveView view{};
    if (curveView(world,view)) {
        if (!world.diagnostics.reserved) return nullptr;
        r.turning = view.index+1;
        r.mirror = view.left;
        r.right = view.right;
        r.forward = view.forward;
        r.cosine = view.cosine;
        r.sine = view.sine;
        r.lateral = view.lateral;
        r.height = view.height;
        r.horizon = view.horizon;
    }
    return pixels;
}
#endif
}

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
#include "Traversal.hpp"
#include <cstdlib>
#endif

int main([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    if (argc==3) {
        if (!readCurve()) return 1;
        const int route=std::atoi(argv[1]), review=std::atoi(argv[2]);
        if (route>=0) return traversal::run(route,review);
        for (int i=0;i<34;++i) traversal::run(i,-1);
        return 0;
    }
#endif
    const uint32_t hash = previewProfileHash();
    std::fwrite(&hash, sizeof(hash), 1, stdout);
    std::fflush(stdout);
    int mode, a, b, c, d, e, f;
    while (std::scanf("%d%d%d%d%d%d%d", &mode, &a, &b, &c, &d, &e, &f) == 7) {
        Report stats{};
        const void* pixels = nullptr;
        if (!mode) {
            pixels = reinterpret_cast<const void*>(renderPreview(a,b,c,d,e,f));
            stats.inspect(*reinterpret_cast<const RendererDiagnostics*>(previewDiagnosticsAddress()),
                          *reinterpret_cast<const SpriteDiagnostics*>(previewSpriteDiagnosticsAddress()));
        }
#ifdef SHOP_GAME
        else {
            unsigned selected;
            if (std::scanf("%u", &selected) != 1 || !readCurve()) return 1;
            pixels = crossing(stats,a,b,c,d,e,f,mode-1,selected);
        }
#endif
        if (!pixels) stats.tic = -1;
        std::fwrite(&stats,sizeof(stats),1,stdout);
        if (pixels && std::fwrite(pixels,4,240*160,stdout) != 240*160) return 1;
        std::fflush(stdout);
    }
}
