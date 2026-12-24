#include "World.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/level/Level.hpp"

World::World()
    : currentSector_(0), baselineStackHash_(0), renderProbeY_(0), renderProbeZ_(0),
      renderProbeCurrentSector_(bsp::InvalidId), renderSectorCache_(bsp::InvalidId),
      renderSectorCacheValid_(false), mobjs_{}, camera{}, diagnostics{}, spriteDiagnostics{} {
    textures::load();
    reset();
}

void World::reset() {
    const auto& map = level::runtime;
    const auto& spawn = map.spawns[0];
    SetView(WorldX::fromRaw(spawn.x), MapCoord::fromRaw(spawn.y), MapCoord::fromRaw(spawn.z),
            SignedAngle{spawn.pitch}, Angle{spawn.fov});
    play::SpawnMapThings(map, mobjs_);
    spriteDiagnostics = {};
    spritePlan = {};
}
void World::SetView(WorldX x, MapCoord y, MapCoord z, SignedAngle pitch, Angle fov) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    camera.projection.setPitch(pitch);
    camera.projection.setVerticalFov(fov);
    renderSectorCacheValid_ = false;
    currentSector_ = locateSector(level::runtime, y, z);
    diagnostics = {};
    diagnostics.currentSector = currentSector_;
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
    diagnostics.pitch = camera.projection.pitch.raw();
    baselineStackHash_ = stackHash(level::runtime, currentSector_);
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
        if (mobj.active) play::TickMobj(level::runtime, mobj);
}

// A moving view keeps diagnostic history. The boom already resolved its
// sector, including which route it took through a shared plane.
void World::FollowView(WorldX x, MapCoord y, MapCoord z, SignedAngle pitch, Angle fov,
                       bsp::SectorId sector) {
    camera.x = x;
    camera.y = y;
    camera.z = z;
    if (camera.projection.pitch != pitch) camera.projection.setPitch(pitch);
    if (camera.projection.verticalFov != fov) camera.projection.setVerticalFov(fov);
    if (sector != currentSector_) {
        const auto hash = stackHash(level::runtime,sector);
        if (hash != baselineStackHash_ && diagnostics.stackTransitions != 0xffffu)
            ++diagnostics.stackTransitions;
        currentSector_ = sector;
        baselineStackHash_ = hash;
    }
    diagnostics.currentSector = currentSector_;
    diagnostics.pitch = camera.projection.pitch.raw();
    diagnostics.verticalFov = camera.projection.verticalFov.raw();
}
