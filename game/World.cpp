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
    : currentSector_(0),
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
    SetView(WorldX::fromRaw(spawn.x), MapCoord::fromRaw(spawn.y), MapCoord::fromRaw(spawn.z),
            SignedAngle{spawn.pitch}, Angle{spawn.fov});
    play::SpawnMapThings(map, mobjs_);
    spriteDiagnostics = {};
}
void World::SetView(
        WorldX x, MapCoord y, MapCoord z,
        SignedAngle pitch, Angle fov) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    camera.projection.setPitch(pitch);
    camera.projection.setVerticalFov(fov);
    renderSectorCacheValid_ = false;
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

void World::Tick(TicCommand cmd) {
    if (cmd.reset) {
        reset();
        return;
    }
    if (cmd.cycleFov) {
        const uint16_t fov = camera.projection.verticalFov.raw();
        camera.projection.setVerticalFov(fov == angle30.raw() ? angle60
            : fov == angle60.raw() ? angle90 : angle30);
    }
    moveCamera(cmd);
    for (auto& mobj : mobjs_)
        if (mobj.active) play::TickMobj(generated::doorway::map, mobj);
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
