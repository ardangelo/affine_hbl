#include "World.hpp"

#include <climits>
#include "SurfaceTextures.hpp"
#include "TileStream.hpp"
#include "generated/demo_assets.gen.hpp"
#include "system/Optimize.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"

EWRAM_BSS uint16_t textures::storage[textures::bytes / 2];
static_assert(textures::jamb == generated::assets::softwareBytes);

namespace {
// At boot the sidewall cache is still empty. Use it as scratch for a
// character block and the map, then replace it with the eight elevations.
void loadSurfaces() {
    using namespace generated::assets;
    using namespace textures;
    static_assert(16384 + sizeof(tilemap) <= jamb);
    auto* data = reinterpret_cast<uint8_t*>(storage);
    const auto* map = data + 16384;
    unpackTiles(storage + 8192, packedMap);
    const auto extract = [&](unsigned dst, unsigned u, unsigned v, unsigned width,
                             bool transpose, bool reverse) {
        for (unsigned y = 0; y < 64; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const unsigned t = reverse ? 63 - y : y;
                const unsigned id = map[((v + t) / 8) * affineMapSize + (u + x) / 8];
                const unsigned at = transpose ? x * 64 + y : y * width + x;
                const unsigned index = data[id * 64 + (t & 7) * 8 + (x & 7)] & 15;
                data[dst + at] = transpose ? jambIndices[index] : index;
            }
        }
    };
    unpackTiles(storage, packedBG0);
    extract(jamb, 256, 0, 128, true, true);
    extract(spillway, 128, 0, 64, false, false);
    extract(throne, 384, 0, 128, false, false);
    unpackTiles(storage, packedBG2);
    extract(spillway + 4096, 0, 128, 64, false, false);
    extract(spillway + 8192, 64, 128, 64, false, true);
    extract(throne + 8192, 128, 128, 128, false, false);
    extract(throne + 16384, 256, 128, 128, false, true);
    unpackTiles(storage, packedSoftware);
}

int32_t roundShift(int64_t value, unsigned bits) {
    return fixed::clampI64(fixed::roundShiftAway(value, bits));
}
uint16_t stackHash(const bsp::MapData& map, bsp::SectorId id) {
    if (id >= map.sectors.count) return 0;
    const auto& sector = map.sectors[id];
    uint16_t hash = 0x811c;
    for (uint8_t i = 0; i < sector.stackCount; ++i)
        hash = uint16_t((hash ^ map.layerStacks[sector.stackOffset + i]) * 257u);
    return hash;
}
void updateProjectionHorizon(Projection& projection) {
    const int32_t baseY = roundShift(
        multiplyWide(
            projection.forwardY,
            projection.focalDistance),
        8);
    projection.horizon = int16_t(
        80 + fixed::roundShiftAway(
            normalizedRatioQ16(baseY, projection.upY),
            16));
}
}


Projection::Projection()
    : focalDistance(80 << 8), forwardY(0), forwardZ(1 << 18),
      upY(1 << 18), upZ(0), verticalFov(angle90), pitch(), horizon(80) {}

void Projection::setVerticalFov(Angle fov) {
    verticalFov = clampVerticalFov(fov);
    const SignedAngle half{int16_t(verticalFov.raw() / 2)};
    const int32_t tangentQ18 = tanKernel(half);
    const int32_t focalQ16 = fixedRatioQ16(80 << 16, tangentQ18 >> 2);
    focalDistance = roundShift(focalQ16, 8);
    updateProjectionHorizon(*this);
}

void Projection::setPitch(SignedAngle angle) {
    pitch = clampPitch(angle);
    const int32_t tangentQ18 = tanKernel(pitch);
    const int32_t secantQ18 = secKernel(pitch);
    const int32_t cosineQ16 = fixedRatioQ16(1 << 16, secantQ18 >> 2);
    const int32_t cosineQ18 = cosineQ16 > (INT32_MAX >> 2) ? INT32_MAX : cosineQ16 << 2;
    const int32_t sineQ18 = roundShift(multiplyWide(tangentQ18, cosineQ18), 18);
    forwardY = sineQ18; forwardZ = cosineQ18;
    upY = cosineQ18; upZ = -sineQ18;
    updateProjectionHorizon(*this);
}
void buildLightingOutputImpl(
    const LightingFrame&, const LightingFrame*,
    PaletteFrame&, EffectFrame&);

void buildLightingOutput(
        const LightingFrame& lighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    buildLightingOutputImpl(
        lighting, nullptr, palette, effects);
}

void updateLightingOutput(
        const LightingFrame& lighting,
        const LightingFrame& previousLighting,
        PaletteFrame& palette,
        EffectFrame& effects) {
    buildLightingOutputImpl(
        lighting, &previousLighting,
        palette, effects);
}

World::World()
    : currentSector_(0), heldKeys_(0), previousHeldKeys_(0),
      baselineStackHash_(0), renderProbeY_(0), renderProbeZ_(0),
      renderProbeCurrentSector_(bsp::InvalidId),
      renderSectorCache_(bsp::InvalidId),
      renderSectorCacheValid_(false), mobjs_{}, camera{}, diagnostics{},
      spriteDiagnostics{} {
    static bool loaded;
    if (!loaded) {
        loadSurfaces();
        loaded = true;
    }
    reset();
}

void World::reset() {
    const auto& map = generated::doorway::map;
    const auto& spawn = map.spawns[0];
    camera.x = WorldX::fromRaw(spawn.x);
    camera.y = MapCoord::fromRaw(spawn.y);
    camera.z = MapCoord::fromRaw(spawn.z);
    camera.projection.setPitch(SignedAngle{spawn.pitch});
    camera.projection.setVerticalFov(Angle{spawn.fov});
    currentSector_ = locateSector(map, camera.y, camera.z);
    heldKeys_ = previousHeldKeys_ = 0;
    diagnostics = {};
    diagnostics.currentSector = currentSector_;
    baselineStackHash_ = stackHash(map, currentSector_);
    renderSectorCacheValid_ = false;
    for (auto& mobj : mobjs_) mobj = {};
    for (uint16_t i = 0; i < map.mapThings.count && i < MaxMobjs; ++i) {
        const auto& thing = map.mapThings[i];
        if (thing.type >= map.thingTypes.count) continue;
        const auto& type = map.thingTypes[thing.type];
        if (type.spawnState >= map.spriteStates.count) continue;
        const auto& state = map.spriteStates[type.spawnState];
        if (state.frame >= map.spriteFrames.count)
            continue;
        const auto sector = locateSector(
            map, MapCoord::fromRaw(thing.yQ8), MapCoord::fromRaw(thing.zQ8));
        if (sector == bsp::InvalidId || sector != thing.sector) continue;
        mobjs_[i] = {
            WorldX::fromRaw(thing.xQ8),
            MapCoord::fromRaw(thing.yQ8),
            MapCoord::fromRaw(thing.zQ8),
            WorldX::fromRaw(thing.velocityXQ8),
            MapCoord::fromRaw(thing.velocityYQ8),
            MapCoord::fromRaw(thing.velocityZQ8),
            thing.type, type.spawnState, sector, Angle{thing.angle},
            state.tics, 1,
        };
    }
    spriteDiagnostics = {};
}
#ifdef RENDER_BENCHMARK
void World::SetBenchmarkPose(
        WorldX x, MapCoord y, MapCoord z,
        SignedAngle pitch, Angle fov) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    camera.projection.setPitch(pitch);
    camera.projection.setVerticalFov(fov);
    currentSector_ = locateSector(
        generated::doorway::map, y, z);
    diagnostics = {};
    diagnostics.currentSector = currentSector_;
    diagnostics.verticalFov =
        camera.projection.verticalFov.raw();
    diagnostics.pitch =
        camera.projection.pitch.raw();
    baselineStackHash_ =
        stackHash(generated::doorway::map, currentSector_);
}
#endif

bool World::Respond(const event::Event& event) {
    const uint16_t bit = event::mask(event.key);
    if (event.type == event::EventType::KeyDown) heldKeys_ |= bit;
    else heldKeys_ &= uint16_t(~bit);
    return true;
}

void World::Tick() {
    if (MoveCamera(CameraStep::Tic)) TickObjects();
}

// The free camera samples controls at display rate. Object state and animation
// still follow fixed timer ticks. Return false on a reset.
bool World::MoveCamera(CameraStep mode) {
    const int32_t step = mode == CameraStep::Refresh ? 32 : 64;
    const auto held = [this](event::Key key) { return (heldKeys_ & event::mask(key)) != 0; };
    const auto rising = [this](event::Key key) {
        const uint16_t bit = event::mask(key);
        return (heldKeys_ & bit) && !(previousHeldKeys_ & bit);
    };
    if (rising(event::Key::Start)) {
        reset();
        return false;
    }
    if (held(event::Key::L) && held(event::Key::R) &&
        (rising(event::Key::L) || rising(event::Key::R)))
        shadowsEnabled = !shadowsEnabled;
    if (held(event::Key::A) && held(event::Key::B) &&
        (rising(event::Key::A) || rising(event::Key::B)))
        paceAt30 = !paceAt30;
    if (rising(event::Key::Select)) {
        const uint16_t fov = camera.projection.verticalFov.raw();
        camera.projection.setVerticalFov(fov == angle30.raw() ? angle60
            : fov == angle60.raw() ? angle90 : angle30);
    }
    int32_t pitch = camera.projection.pitch.raw();
    if (held(event::Key::A)) pitch -= step == 32 ? 91 : 182;
    if (held(event::Key::B)) pitch += step == 32 ? 91 : 182;
    if (camera.projection.pitch.raw() != pitch)
        camera.projection.setPitch(SignedAngle{int16_t(pitch)});

    const MapCoord previousY = camera.y;
    const MapCoord previousZ = camera.z;
    const int32_t direction = (held(event::Key::Up) ? 1 : 0) - (held(event::Key::Down) ? 1 : 0);
    if (direction) {
        camera.y +=
            MapCoord::fromRaw(roundShift(camera.projection.forwardY * direction * step, 18));
        camera.z +=
            MapCoord::fromRaw(roundShift(camera.projection.forwardZ * direction * step, 18));
    }
    const int32_t strafe = (held(event::Key::Right) ? 1 : 0) - (held(event::Key::Left) ? 1 : 0);
    camera.x += WorldX::fromRaw(strafe * step);
    const int32_t vertical = (held(event::Key::R) ? 1 : 0) - (held(event::Key::L) ? 1 : 0);
    camera.y += MapCoord::fromRaw(vertical * step);

    previousHeldKeys_ = heldKeys_;
    const int32_t yStep =
        (camera.y.raw() > previousY.raw()) - (camera.y.raw() < previousY.raw());
    const int32_t zStep =
        (camera.z.raw() > previousZ.raw()) - (camera.z.raw() < previousZ.raw());
    auto located = locateSector(generated::doorway::map, camera.y, camera.z);
    if (yStep != 0 || zStep != 0) {
        const auto ahead = locateSector(
            generated::doorway::map,
            camera.y + MapCoord::fromRaw(yStep),
            camera.z + MapCoord::fromRaw(zStep));
        if (ahead != bsp::InvalidId) located = ahead;
    }
    const uint16_t hash = stackHash(generated::doorway::map, located);
    if (hash != baselineStackHash_) {
        if (diagnostics.stackTransitions != 0xffffu) ++diagnostics.stackTransitions;
        baselineStackHash_ = hash;
    }
    currentSector_ = located;
    diagnostics.currentSector = located;

    return true;
}

void World::TickObjects() {
    const auto& map = generated::doorway::map;
    for (auto& mobj : mobjs_) {
        if (!mobj.active || mobj.type >= map.thingTypes.count ||
            mobj.state >= map.spriteStates.count) {
            mobj.active = 0;
            continue;
        }
        const WorldX previousX = mobj.x;
        const MapCoord previousMobjY = mobj.y;
        const MapCoord previousMobjZ = mobj.z;
        // Patrol the lane between the jambs. Reverse at the ends
        // instead of walking through the side walls.
        if (mobj.velocityX.raw() && __builtin_abs(mobj.x.raw() + mobj.velocityX.raw()) > 4 * 256) {
            mobj.velocityX = WorldX::fromRaw(-mobj.velocityX.raw());
            mobj.facing = Angle{uint16_t(-mobj.facing.raw())};
        }
        mobj.x += mobj.velocityX;
        mobj.y += mobj.velocityY;
        mobj.z += mobj.velocityZ;
        const auto sector = mobj.y == previousMobjY && mobj.z == previousMobjZ
                                ? mobj.sector
                                : locateSector(map, mobj.y, mobj.z);
        if (sector == bsp::InvalidId) {
            mobj.x = previousX;
            mobj.y = previousMobjY;
            mobj.z = previousMobjZ;
            mobj.velocityX = WorldX{};
            mobj.velocityY = MapCoord{};
            mobj.velocityZ = MapCoord::fromRaw(-mobj.velocityZ.raw());
            mobj.facing = Angle{uint16_t(mobj.facing.raw() + 0x8000)};
        } else {
            mobj.sector = sector;
        }
        if (mobj.stateTics != 0) {
            --mobj.stateTics;
            if (mobj.stateTics == 0) {
                const auto next = map.spriteStates[mobj.state].next;
                if (next >= map.spriteStates.count) {
                    mobj.active = 0;
                    continue;
                }
                const auto& nextState = map.spriteStates[next];
                if (nextState.frame >= map.spriteFrames.count) {
                    mobj.active = 0;
                    continue;
                }
                mobj.state = next;
                mobj.stateTics = nextState.tics;
            }
        }
    }
}

void initializeFrameConstants(RenderFrame& frame) {
    if (frame.window[0].win0V == 0x00a0 &&
        frame.window[0].win1V == 0x00a0)
        return;
    for (uint16_t row = 0; row < 160; ++row) {
        frame.window[row].win0V = 0x00a0;
        frame.window[row].win1V = 0x00a0;
    }
    frame.affine[160] = {};
    frame.window[160] = {};
    frame.flags[160] = 0;
}
