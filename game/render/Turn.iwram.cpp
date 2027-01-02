#define SHOP_RASTER 1
#if defined(SHOP_GAME) || __has_include("turn_profile.hpp")
#include "TurnRaster.hpp"
#include "ElbowRaster.hpp"
#include "game/level/Reverse.hpp"

namespace turns {
#if !defined(SHOP_ELBOW) || !defined(SHOP_GAME)
namespace {
constexpr int stride = 60;
#ifndef SHOP_GAME
struct alignas(4) Image { uint8_t pixels[height * stride]; };
EWRAM_BSS Image base[2][2];
EWRAM_BSS Pose saved[2][2];
EWRAM_BSS unsigned activeSlot;
EWRAM_BSS unsigned cachedRows[2];
struct Pending {
    Pose pose;
    unsigned side, slot, rows;
    bool valid;
};
EWRAM_BSS Pending pending;
#ifdef TURN_STAGED
EWRAM_BSS DeferredView deferred{{0},0};
enum Phase : unsigned { Sectors, Walls, Portals };
EWRAM_BSS Phase phase;
#endif
#endif
}

#ifndef SHOP_GAME
EWRAM_BSS unsigned progress[2];
EWRAM_BSS unsigned activeBuilds;
GBA_COLD_CODE void request(const Camera& camera, MapCoord front, MapCoord back, unsigned slot) {
    slot &= 1;
    const bool switched = activeSlot != slot;
    activeSlot = slot;
    bool changed = false;
    for (unsigned i = 0; i < 2; ++i) {
        Pose pose{camera.x.raw(), camera.y.raw(), (i ? back : front).raw(),
                  camera.projection.pitch.raw(), camera.projection.verticalFov.raw()};
        if (!switched && poses[i].matches(pose)) continue;
        changed = true;
        const bool resume = pending.valid && pending.slot == slot && pending.side == i &&
                            pending.pose.matches(pose);
        cachedRows[i] = resume ? pending.rows : saved[slot][i].matches(pose) ? height : 0;
        if (cachedRows[i] < height) saved[slot][i] = {};
        poses[i] = pose;
        progress[i] = 0;
        built[i] = resume;
    }
    if (changed) {
        pending.valid = false;
#ifdef TURN_STAGED
        phase = Sectors;
#endif
    }
}

#endif

GBA_COLD_CODE bool raster(const Camera& current, int z) {
    auto camera = current;
    camera.z = MapCoord::fromRaw(z);
#ifdef SHOP_FOLDED
    const auto& map = camera.reverse ? reverseView::map : level::runtime;
#else
    const auto& map = level::runtime;
#endif
    const auto sector = locateSector(map, camera.y, camera.z);
    if (sector == bsp::InvalidId) return false;
    auto& s = source[0];
    renderCode::geometry();
#ifdef TURN_STAGED
    // A job may span multiple simulation tics. Keep the private frame
    // and span across overlay changes, never pointers into workspace.
    static_assert(!generated::profile::compact);
    if (phase == Sectors) {
        if (rasterizeView(map, camera, sector, s.frame, s.light, scratchDepth,
                          &s.page, &deferred)) return false;
        phase = Walls;
        return true;
    }
    if (phase == Walls && !deferred.span.seamEnd) {
        appendWalls(s.page, camera, deferred.wallRoot, deferred.span);
        if (deferred.span.end) {
            phase = Portals;
            return true;
        }
    }
    if (deferred.span.end) drawGraphPortals(s.page, camera, s.frame);
    phase = Sectors;
    return true;
#else
    return !rasterizeView(map, camera, sector, s.frame, s.light, scratchDepth, &s.page);
#endif
}

#ifndef SHOP_GAME
GBA_COLD_CODE bool buildGeometry(const Camera& current, unsigned side) {
#ifdef TURN_STAGED
    if (phase == Sectors)
#endif
        ++activeBuilds;
    if (!raster(current,poses[side].z)) return false;
#ifdef TURN_STAGED
    if (phase != Sectors) return true;
#endif
    built[!side] = false;
    built[side] = true;
    // Live rows can survive stepping away from a partially sampled endpoint.
    if (!progress[side]) progress[side] = 1;
    return true;
}

GBA_COLD_CODE bool needsGeometry(unsigned side) {
    if (cachedRows[side]==height) return false;
    return !built[side] && progress[side] < complete;
}

GBA_COLD_CODE Layers layers(unsigned) {
    auto& s = source[0];
    return {s.frame, s.light, s.page};
}

#endif

TURN_CODE __attribute__((noinline)) void pack(uint8_t* row, const uint8_t* target) {
    auto* packed = reinterpret_cast<uint32_t*>(row);
    const auto* pixels = reinterpret_cast<const uint32_t*>(target);
    for (unsigned i=0; i<stride/4; ++i)
        packed[i] = pixels[2*i] | (pixels[2*i+1] << 4);
}

#ifndef SHOP_GAME
// While both active views are complete the raster workspace is idle.
// Write only the other slot's static rows. Never touch the live
// projection surfaces, and publish a saved key only after the last row.
GBA_COLD_CODE bool predict(const Camera& c, const Elbow& next) {
    if (!ready() || pending.valid) return false;
    const unsigned slot = !activeSlot;
    for (unsigned i=0; i<2; ++i) {
        Pose pose{c.x.raw(),c.y.raw(),i ? next.outZ : next.inZ,
                  c.projection.pitch.raw(),c.projection.verticalFov.raw()};
        if (saved[slot][i].matches(pose)) continue;
        saved[slot][i] = {};
#ifdef TURN_STAGED
        // Forecasting can redirect before the first row is available.
        if (!pending.pose.matches(pose)) phase = Sectors;
        pending.pose = pose;
#endif
        if (!raster(c,pose.z)) return false;
#ifdef TURN_STAGED
        if (phase != Sectors) return true;
#endif
        pending = {pose,i,slot,0,true};
        break;
    }
    return true;
}

TURN_CODE void predictRow() {
    alignas(4) uint8_t row[width];
    const auto& s = source[0];
    unsigned y = pending.rows++;
    staticRow(row,2*y+1,{s.frame,s.light,s.page});
    pack(base[pending.slot][pending.side].pixels+y*stride,row);
    if (pending.rows==height) {
        saved[pending.slot][pending.side] = pending.pose;
        pending.valid = false;
    }
}

GBA_COLD_CODE void cancelPrediction() {
    pending.valid = false;
#ifdef TURN_STAGED
    if (ready()) phase = Sectors;
#endif
}
GBA_COLD_CODE bool predicting() { return pending.valid; }

TURN_CODE __attribute__((noinline)) void restore(uint8_t* dst, const uint8_t* packed) {
    auto* out = reinterpret_cast<uint32_t*>(dst);
    const auto* in = reinterpret_cast<const uint32_t*>(packed);
    #pragma GCC unroll 8
    for (unsigned i=0; i<stride/4; ++i) out[i] = in[i];
}

GBA_COLD_CODE void beginSampling() { loadTurn(); }

GBA_OPTIMIZE("Os") TURN_CODE void sample(unsigned side, const Layers& src) {
    auto& cursor = progress[side];
    if (!cursor) cursor = 1;
    int y = cursor - 1;
    auto* dst = view[side].pixels;
    auto* row = base[activeSlot][side].pixels + y*stride;
    auto* target = dst + y*pitch;
    if (unsigned(y)<cachedRows[side]) {
        // Restoring is much cheaper than sampling. Amortize the timer
        // and interworking calls across eight rows of predictable work.
        const unsigned rows = cachedRows[side]-y;
        const unsigned n = rows < 8 ? rows : 8;
        for (unsigned j=0; j<n; ++j)
            restore(target+j*pitch,row+j*stride);
        cursor += n-1;
    } else {
        alignas(4) uint8_t pixels[width];
        staticRow(pixels, 2*y+1, src);
        pack(row,pixels);
        restore(target,row);
    }
    if (++cursor == complete) {
        dirty[side] = {height,0};
        saved[activeSlot][side] = poses[side];
    }
}

GBA_COLD_CODE void refresh(bool side, const ObjFrame& page, const uint32_t* fragments) {
    auto* dst = view[side].pixels;
    auto& band = dirty[side];
    loadTurn();
    for (int y=band.first; y<band.end; ++y)
        restore(dst + y*pitch, base[activeSlot][side].pixels + y*stride);
    band = {height, 0};
    objects(dst, page, fragments, 0, page.actorCount, &band);
}

#else
TURN_CODE __attribute__((noinline)) void sample(unsigned image, const Layers& src) {
    alignas(4) uint8_t pixels[width];
    for (unsigned y=0; y<imageRows; ++y) {
        staticRow(pixels, 2*y+1, src);
        pack(view[image].pixels + y*pitch, pixels);
    }
}

GBA_COLD_CODE bool prepareImage(unsigned image, const Camera& camera) {
    if (!raster(camera,camera.z.raw())) return false;
    const auto& src = source[0];
    loadTurn();
    sample(image,{src.frame,src.light,src.page});
    return true;
}

#ifndef SHOP_FOLDED
namespace {
// The two gallery guards stay at their authored feet. Cache the two
// clipped poses of each independently, with zero for transparent pixels.
struct Patch {
    unsigned offset;
    uint32_t bits, original;
};
struct Stamp {
    unsigned first, count;
};
EWRAM_BSS Surface scratch;
EWRAM_BSS Stamp stamps[level::cameraPath::imageCount][4];
EWRAM_BSS unsigned selectedPose[level::cameraPath::imageCount];
EWRAM_BSS Patch patches[768];
EWRAM_BSS unsigned used;
}

GBA_COLD_CODE bool capturePose(unsigned image, unsigned slot, const Camera& camera, const Mobj (&pool)[MaxMobjs]) {
    auto& src = source[0];
    const auto matrices = src.page.matrixCount;
    SpriteDiagnostics diag{};
    renderCode::actors();
    emitActors(level::runtime,camera,pool,src.frame,src.light,scratchDepth,src.page,diag,false);
    auto& stamp = stamps[image][slot];
    stamp.first = used;
    Band rows{height,0};
    loadTurn();
    objects(scratch.pixels,src.page,actorFragments(src.page),0,src.page.actorCount,&rows);
    src.page.matrixCount = matrices;
    if (diag.admittedObjects != 1 || diag.droppedObjects) return false;
    // Store only covered words. Rebuilding the nibble mask on a pose
    // change saves 3 KiB for the common view after a fork.
    for (int i=rows.first*pitch; i<rows.end*pitch; i+=4) {
        uint32_t bits, original;
        __builtin_memcpy(&bits,scratch.pixels+i,4);
        if (!bits) continue;
        if (used == sizeof(patches)/sizeof(Patch)) return false;
        __builtin_memset(scratch.pixels+i,0,4);
        __builtin_memcpy(&original,view[image].pixels+i,4);
        patches[used++] = {unsigned(i),bits,original};
    }
    stamp.count = used-stamp.first;
    return stamp.count > 0;
}

// Restore both old silhouettes before overlaying the new pair far to near.
GBA_COLD_CODE void showPoses(unsigned image, unsigned nearPose, unsigned farPose) {
    auto& selected = selectedPose[image];
    const unsigned key = nearPose + 8*farPose;
    if (selected == key) return;
    auto* dst = view[image].pixels;
    const unsigned ids[] = {selected/8, selected%8, farPose, nearPose};
    for (unsigned k=0; k<4; ++k) {
        const unsigned id = ids[k];
        if (!id) continue;
        const auto& stamp = stamps[image][id-1];
        for (unsigned i=0; i<stamp.count; ++i) {
            const auto& p = patches[stamp.first+i];
            uint32_t word = p.original;
            if (k >= 2) {
                __builtin_memcpy(&word,dst+p.offset,4);
                uint32_t mask = p.bits | (p.bits>>2);
                mask = ((mask | (mask>>1)) & 0x11111111u)*15;
                word = p.bits | (word & ~mask);
            }
            __builtin_memcpy(dst+p.offset,&word,4);
        }
    }
    selected = key;
}

// Inverse of the active column transform for reticles and guard timers.
// Convert the source point into a ray on the same plane as project().
GBA_COLD_CODE bool locate(const CurveView& v, bool outgoing, const Camera& reference,
                           const ProjectedPoint& point, int& x, int& y) {
    const int hand = v.left ? -1 : 1;
    const int f = (reference.projection.focalDistance+128)>>8;
    Warp warp[2];
    makeWarps(warp,{0,false,false,v.left,&v},f);
    const int zoom = warp[outgoing].zoom;
    const int u = hand*((point.xQ8-120*256)*16 - f*v.lateral) - warp[outgoing].shift;
    const int ratio = fixedRatioQ16(u,zoom*f)>>4;
    const int depth = outgoing ? v.sine - ((ratio*v.cosine)>>12)
                               : v.cosine + ((ratio*v.sine)>>12);
    if (depth < 1024) return false;
    const int side = outgoing ? v.cosine + ((ratio*v.sine)>>12)
                              : ((ratio*v.cosine)>>12) - v.sine;
    const int q = sdiv(side*v.focal,depth);
    const int cut = planeCut(v.cosine,v.sine,v.focal);
    if (outgoing != ((v.cosine+v.sine)*q + (v.sine-v.cosine)*v.focal > cut)) return false;
    x = 120 + hand*q;
    const int dy = point.yQ8 - reference.projection.horizon*256
                   + ((v.height-reference.y.raw())*f>>4);
    y = v.horizon + sdiv(dy*v.focal, (f*((zoom*depth+128)>>8)+128)>>8);
    return x >= 0 && x < 240 && y >= 0 && y < 160;
}

#endif

// Called with the turn overlay still resident. Keep the 160-row cleanup
// out of the slow code section, including on the other display page.
TURN_CODE __attribute__((noinline)) GBA_OPTIMIZE("O2", "no-tree-loop-distribute-patterns")
void clearBackdrop(RenderFrame& frame,LightingFrame& lights,MapDepthFrame& depth) {
    for (unsigned y=0; y<160; ++y) {
        frame.flags[y]=0;
        auto& w=frame.window[y];
        w.win0H=w.win1H=0;
        w.win0V=w.win1V=160;
        w.winIn=0x1010;
        lights.rows[y]={{InvalidLightingGroup,0,0,0},{InvalidLightingGroup,0,0,0}};
        depth.rows[y]={};
    }
}

GBA_COLD_CODE void backdrop(const CurveView& view, const Camera& reference, ObjFrame& page) {
    beginBackdrop(page);
    const auto& p = reference.projection;
    const int sourceF = (p.focalDistance+128)>>8;
    const int origin = (2*padding+p.horizon)*2048 - (sourceF*(view.height-reference.y.raw()) >> 1);
    loadTurn();
    project({0,false,false,view.left,&view}, view.focal, view.horizon, page.words,
            sourceF, origin, view.lateral);
}
#endif

#ifndef SHOP_GAME
GBA_COLD_CODE bool compose(Turn turn, const Camera& camera, const Camera& baseCamera, ObjFrame& page, uint32_t* fragments) {
    if (!ready() || unsigned(turn.step) > steps) return false;
    const unsigned side = turn.outgoing;
    const auto& p = camera.projection;
    const int focal = (p.focalDistance + 128) >> 8;
    // Reject unsupported projections before sampling outside the prepared images.
    if (focal > 120 || focal < 79 || p.horizon < 66 || p.horizon > 94) return false;
    const auto& src = baseCamera.projection;
    const Pose pose{baseCamera.x.raw(), baseCamera.y.raw(), camera.z.raw(),
                    src.pitch.raw(), src.verticalFov.raw()};
    if (!poses[side].matches(pose)) return false;
    // Camera Y points up and source rows point down. On the same
    // 16-unit plane as X, Q8 displacement gives a Q12 offset in
    // full pixels. Keep fractional half-rows until the final lookup.
    const int sourceF = (src.focalDistance+128)>>8;
    if (sourceF < 79 || sourceF > 120) return false;
    const int dy = camera.y.raw() - pose.y;
    const int origin = (2*padding+src.horizon)*2048 - (sourceF*dy >> 1);
    if (unsigned(origin) >= ((height+2*padding)<<12)) return false;
    refresh(side, page, fragments);
    if (!publish(page)) return false;
    project(turn, focal, p.horizon, fragments, sourceF, origin, camera.x.raw() - pose.x);
    return true;
}
#endif
#endif
#ifdef SHOP_GAME
GBA_COLD_CODE void beginBackdrop(ObjFrame& page) {
#if defined(SHOP_ELBOW) && defined(SHOP_EXPOSURE)
    page.roomLighting = true;
#endif
    page.wallWordCount = page.fragmentWords = page.wallCycles = 0;
    page.matrixCount = page.actorCount = page.entryCount = 0;
    page.portal.view = PortalFrame::Empty;
#if defined(SHOP_ELBOW) && !defined(SHOP_EXPOSURE)
    page.roomLighting=true;
    static_assert(WallWordCapacity==304*8 && FirstStreamTile%2==0);
    internMatrix(page,{0,128,128,0});
    // Transpose one sample column into each OBJ tile row. The last
    // strip is only 24 samples across. In the bottom band just the
    // left two tile columns are visible, so pair adjacent objects.
    for (unsigned i=0;i<12;++i) {
        const unsigned strip=i%4;
        const unsigned tile=i<8 ? (i/4)*120+strip*32 :
                                  240+(strip/2)*32+(strip%2)*4;
        auto& o=page.oam[i];
        o.attr0=(i/4)*64|0x2300;
        o.attr1=strip*64|0x8000;
        o.attr2=(FirstStreamTile+tile)|0x400;
    }
    page.entryCount=12;
    page.wallWordCount=WallWordCapacity;
#else
    static_assert(WallWordCapacity==12*128);
    publish(page);
    for (int i=0; i<page.entryCount; ++i) page.oam[i].attr2 |= 0x400;
    page.wallWordCount = page.fragmentWords;
    page.actorCount = page.fragmentWords = 0;
#endif
    page.wallCycles = 4 * objCycles(64);
}
#endif
}
#endif
