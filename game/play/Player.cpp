#include "game/World.hpp"
#include "game/generated/doorway_map.gen.hpp"

void World::moveCamera(TicCommand cmd) {
    constexpr int step = 32;
    const MapCoord previousY = camera.y;
    const MapCoord previousZ = camera.z;
    // Keep the original rounding and pitch sampling at each half-step.
    for (int i = 0; i < 2; ++i) {
        auto& p = camera.projection;
        if (cmd.pitch) p.setPitch(SignedAngle{int16_t(p.pitch.raw() + cmd.pitch * 91)});
        if (cmd.forward) {
            camera.y +=
                MapCoord::fromRaw(fixed::roundShiftAway(p.forwardY * cmd.forward * step, 18));
            camera.z +=
                MapCoord::fromRaw(fixed::roundShiftAway(p.forwardZ * cmd.forward * step, 18));
        }
    }
    camera.x += WorldX::fromRaw(cmd.strafe * 2 * step);
    camera.y += MapCoord::fromRaw(cmd.vertical * 2 * step);

    const int32_t yStep = (camera.y.raw() > previousY.raw()) - (camera.y.raw() < previousY.raw());
    const int32_t zStep = (camera.z.raw() > previousZ.raw()) - (camera.z.raw() < previousZ.raw());
    // On a shared edge the sector ahead owns the player.
    const auto& map = generated::doorway::runtime;
    auto located =
        locateSector(map, camera.y + MapCoord::fromRaw(yStep), camera.z + MapCoord::fromRaw(zStep));
    if (located == bsp::InvalidId && (yStep || zStep))
        located = locateSector(map, camera.y, camera.z);
    const uint16_t hash = stackHash(map, located);
    if (hash != baselineStackHash_) {
        if (diagnostics.stackTransitions != 0xffffu) ++diagnostics.stackTransitions;
        baselineStackHash_ = hash;
    }
    currentSector_ = located;
    diagnostics.currentSector = located;
}
