#include "World.hpp"

#include <climits>

#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/fanroom_map.gen.hpp"
#include "math/division.hpp"
#include "math/trig.hpp"

namespace {
int32_t roundShift(int64_t value, unsigned bits) {
    return fixed::clampI64(fixed::roundShiftAway(value, bits));
}
uint16_t stackHash(const bsp::MapData& map, bsp::SubsectorId id) {
    if (id >= map.subsectors.count) return 0;
    const auto& subsector = map.subsectors[id];
    uint16_t hash = 0x811c;
    for (uint8_t i = 0; i < subsector.stackCount; ++i)
        hash = uint16_t((hash ^ map.layerStacks[subsector.stackOffset + i]) * 257u);
    return hash;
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
    : map_(nullptr), mapId_(1), currentSubsector_(0), heldKeys_(0), previousHeldKeys_(0),
      baselineStackHash_(0), camera{}, diagnostics{} {
    loadMap(1);
}

void World::loadMap(uint16_t mapId) {
    mapId_ = mapId & 1u;
    map_ = mapId_ == 0 ? &generated::fanroom::map : &generated::doorway::map;
    const auto& spawn = map_->spawns[0];
    camera.x = WorldX::fromRaw(spawn.x);
    camera.y = MapCoord::fromRaw(spawn.y);
    camera.z = MapCoord::fromRaw(spawn.z);
    camera.projection.setPitch(SignedAngle{spawn.pitch});
    camera.projection.setVerticalFov(Angle{spawn.fov});
    currentSubsector_ = locateSubsector(*map_, camera.y, camera.z);
    heldKeys_ = previousHeldKeys_ = 0;
    diagnostics = {};
    diagnostics.mapId = mapId_;
    diagnostics.currentSubsector = currentSubsector_;
    baselineStackHash_ = stackHash(*map_, currentSubsector_);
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
    if (rising(event::Key::Start) && held(event::Key::L) && held(event::Key::R)) {
        loadMap(uint16_t(mapId_ ^ 1u));
        return;
    }
    if (rising(event::Key::Start)) {
        const uint16_t current = mapId_;
        loadMap(current);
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
    const auto located = locateSubsector(*map_, camera.y, camera.z);
    const uint16_t hash = stackHash(*map_, located);
    if (hash != baselineStackHash_) {
        if (diagnostics.stackTransitions != 0xffffu) ++diagnostics.stackTransitions;
        baselineStackHash_ = hash;
    }
    currentSubsector_ = located;
    diagnostics.currentSubsector = located;
}
