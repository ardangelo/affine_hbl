#include "World.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/generated/doorway_map.gen.hpp"

World::World()
    : currentSector_(0), baselineStackHash_(0), renderProbeY_(0), renderProbeZ_(0),
      renderProbeCurrentSector_(bsp::InvalidId), renderSectorCache_(bsp::InvalidId),
      renderSectorCacheValid_(false), mobjs_{}, camera{}, diagnostics{}, spriteDiagnostics{} {
    textures::load();
    reset();
}

void World::reset() {
    const auto& map = generated::doorway::runtime;
    const auto& spawn = map.spawns[0];
    SetView(WorldX::fromRaw(spawn.x), MapCoord::fromRaw(spawn.y), MapCoord::fromRaw(spawn.z),
            SignedAngle{spawn.pitch}, Angle{spawn.fov});
    play::SpawnMapThings(map, mobjs_);
    spriteDiagnostics = {};
}
void World::SetView(WorldX x, MapCoord y, MapCoord z, SignedAngle pitch, Angle fov) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    camera.projection.setPitch(pitch);
    camera.projection.setVerticalFov(fov);
    renderSectorCacheValid_ = false;
    currentSector_ = locateSector(generated::doorway::runtime, y, z);
    diagnostics = {};
    diagnostics.currentSector = currentSector_;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
    baselineStackHash_ = stackHash(generated::doorway::runtime, currentSector_);
}

void World::Tick(TicCommand cmd) {
    if (cmd.reset) {
        reset();
        return;
    }
    if (cmd.cycleFov) {
        const uint16_t fov = camera.projection.verticalFov.raw();
        camera.projection.setVerticalFov(fov == angle30.raw()   ? angle60
                                         : fov == angle60.raw() ? angle90
                                                                : angle30);
    }
    moveCamera(cmd);
    for (auto& mobj : mobjs_)
        if (mobj.active) play::TickMobj(generated::doorway::runtime, mobj);
}
