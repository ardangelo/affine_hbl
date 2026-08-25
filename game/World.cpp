#include "World.hpp"

#include <climits>

#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"

namespace {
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
}
void buildLightingOutput(const LightingFrame& lighting, PaletteFrame& palette,
                         EffectFrame& effects) {
    static_assert(generated::assets::paletteColorCount == LightingPaletteColors);
    for (uint16_t row = 0; row < 161; ++row) {
        auto& paletteLine = palette.rows[row];
        auto& effect = effects.rows[row];
        const auto& line = lighting.rows[row];
        if (row != 0) {
            const auto& previous = lighting.rows[row - 1];
            if (line.front.group == previous.front.group &&
                line.front.lightLevel == previous.front.lightLevel &&
                line.back.group == previous.back.group &&
                line.back.lightLevel == previous.back.lightLevel) {
                for (uint8_t color = 0; color < LightingPaletteColors; ++color)
                    paletteLine.colors[color] = palette.rows[row - 1].colors[color];
                effect = effects.rows[row - 1];
                continue;
            }
        }
        const uint16_t* full = &generated::assets::shadePalette[
            uint16_t(LightingLevelCount - 1) * LightingPaletteColors];
        for (uint8_t color = 0; color < LightingPaletteColors; ++color)
            paletteLine.colors[color] = full[color];
        effect = {};

        const bool frontValid = line.front.group < bsp::LightingGroupCount;
        const bool backValid = line.back.group < bsp::LightingGroupCount;
        if (!frontValid && !backValid) continue;

        const LayerLighting entries[2] = {line.front, line.back};
        for (uint8_t depth = 0; depth < 2; ++depth) {
            const auto& entry = entries[depth];
            if (entry.group >= bsp::LightingGroupCount) continue;
            const uint8_t offset =
                uint8_t(generated::assets::lightingGroupOffsets[entry.group] - 1);
            const uint8_t count =
                generated::assets::lightingGroupCounts[entry.group];
            const uint8_t level = entry.lightLevel < LightingLevelCount
                ? entry.lightLevel : uint8_t(LightingLevelCount - 1);
            const uint16_t* source =
                &generated::assets::shadePalette[
                    uint16_t(level) * LightingPaletteColors + offset];
            for (uint8_t color = 0; color < count; ++color)
                paletteLine.colors[uint8_t(offset + color)] = source[color];
        }

        if (!frontValid || !backValid ||
            line.front.group != line.back.group ||
            line.front.lightLevel == line.back.lightLevel)
            continue;
        const uint8_t bright = line.front.lightLevel > line.back.lightLevel
            ? line.front.lightLevel : line.back.lightLevel;
        const uint8_t dark = line.front.lightLevel < line.back.lightLevel
            ? line.front.lightLevel : line.back.lightLevel;
        const uint8_t group = line.front.group;
        const uint8_t offset =
            uint8_t(generated::assets::lightingGroupOffsets[group] - 1);
        const uint8_t count = generated::assets::lightingGroupCounts[group];
        const uint16_t* source =
            &generated::assets::shadePalette[
                uint16_t(bright) * LightingPaletteColors + offset];
        for (uint8_t color = 0; color < count; ++color)
            paletteLine.colors[uint8_t(offset + color)] = source[color];
        effect.blendControl =
            line.front.lightLevel < line.back.lightLevel ? 0x00c4 : 0x00c8;
        effect.blendAlpha = 0;
        effect.blendY = generated::assets::residualEffect[
            uint16_t(group) * LightingLevelCount * LightingLevelCount +
            uint16_t(bright) * LightingLevelCount + dark];
    }
}


Projection::Projection()
    : focalDistance(80 << 8), forwardY(0), forwardZ(1 << 18),
      upY(1 << 18), upZ(0), verticalFov(angle90), pitch() {}

void Projection::setVerticalFov(Angle fov) {
    verticalFov = clampVerticalFov(fov);
    const SignedAngle half{int16_t(verticalFov.raw() / 2)};
    const int32_t tangentQ18 = tanKernel(half);
    const int32_t focalQ16 = fixedRatioQ16(80 << 16, tangentQ18 >> 2);
    focalDistance = roundShift(focalQ16, 8);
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
}

World::World()
    : currentSector_(0), heldKeys_(0), previousHeldKeys_(0),
      baselineStackHash_(0), camera{}, diagnostics{} {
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
}

bool World::Respond(const event::Event& event) {
    const uint16_t bit = event::mask(event.key);
    if (event.type == event::EventType::KeyDown) heldKeys_ |= bit;
    else heldKeys_ &= uint16_t(~bit);
    return true;
}

void World::Tick() {
    const auto held = [this](event::Key key) { return (heldKeys_ & event::mask(key)) != 0; };
    const auto rising = [this](event::Key key) {
        const uint16_t bit = event::mask(key);
        return (heldKeys_ & bit) && !(previousHeldKeys_ & bit);
    };
    if (rising(event::Key::Start)) {
        reset();
        return;
    }
    if (rising(event::Key::Select)) {
        const uint16_t fov = camera.projection.verticalFov.raw();
        camera.projection.setVerticalFov(fov == angle30.raw() ? angle60
            : fov == angle60.raw() ? angle90 : angle30);
    }
    int32_t pitch = camera.projection.pitch.raw();
    if (held(event::Key::A)) pitch -= 0x00b6;
    if (held(event::Key::B)) pitch += 0x00b6;
    camera.projection.setPitch(SignedAngle{int16_t(pitch)});

    const MapCoord previousY = camera.y;
    const MapCoord previousZ = camera.z;
    const int32_t direction = (held(event::Key::Up) ? 1 : 0) - (held(event::Key::Down) ? 1 : 0);
    if (direction) {
        camera.y += MapCoord::fromRaw(roundShift(int64_t(camera.projection.forwardY * direction) << 6, 18));
        camera.z += MapCoord::fromRaw(roundShift(int64_t(camera.projection.forwardZ * direction) << 6, 18));
    }
    const int32_t strafe = (held(event::Key::Right) ? 1 : 0) - (held(event::Key::Left) ? 1 : 0);
    camera.x += WorldX::fromRaw(strafe * 64);
    const int32_t vertical = (held(event::Key::R) ? 1 : 0) - (held(event::Key::L) ? 1 : 0);
    camera.y += MapCoord::fromRaw(vertical * 64);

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
}
