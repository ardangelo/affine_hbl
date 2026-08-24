#include <cassert>

#include "game/World.hpp"
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/fanroom_map.gen.hpp"

int main() {
    static_assert(hblankPublishedRow(0) == 1);
    static_assert(hblankPublishedRow(158) == 159);
    static_assert(hblankPublishedRow(159) == -1);
    static_assert(hblankPublishedRow(160) == -1);
    static_assert(hblankPublishedRow(227) == -1);
    Projection projection;
    projection.setVerticalFov(angle90);
    assert(projection.focalDistance == (80 << 8));
    projection.setPitch(SignedAngle{0x1555});
    assert(projection.forwardY > 0);
    assert(projection.forwardZ > 0);
    assert(projection.upY > 0);
    assert(projection.upZ < 0);

    const auto& fan = generated::fanroom::map;
    assert(locateSubsector(fan, MapCoord::fromInteger(0), MapCoord::fromInteger(4)) == 0);
    assert(locateSubsector(fan, MapCoord::fromInteger(40), MapCoord::fromInteger(40)) == fan.subsectors.count - 1);
    Camera camera{WorldX::fromInteger(0), MapCoord::fromInteger(0), MapCoord::fromInteger(4), Projection{}};
    camera.projection.setVerticalFov(angle60);
    RasterRow raster[160]{};
    rasterizeView(fan, camera, 0, raster);
    const auto& fanHits = raster[80].layers;
    assert(fanHits[0].valid && fanHits[1].valid);
    assert(fanHits[0].lambda == fanHits[1].lambda);
    assert(fan.sidedefs[fanHits[0].sidedef].layer == fan.layerStacks[fan.sectors[0].stackOffset]);

    const auto& door = generated::doorway::map;
    assert(locateSubsector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(12)) == 0);
    assert(locateSubsector(door, MapCoord::fromInteger(0), MapCoord::fromInteger(20)) == 1);
    rasterizeView(door, camera, 0, raster);
    const auto& doorHits = raster[80].layers;
    assert(doorHits[0].valid && doorHits[1].valid);
    assert(doorHits[0].linedef == 2);
    assert(doorHits[1].linedef == 5);
    assert(doorHits[0].lambda < doorHits[1].lambda);

    World world;
    RenderFrame frame{};
    world.Render(frame);
    assert(world.diagnostics.mapId == 1);
    assert(world.diagnostics.primaryHits != 0);
    assert(world.diagnostics.secondaryHits != 0);
    assert(world.diagnostics.compositionConflicts == 0);
    assert(frame.lines[80].flags == 3);
    assert(frame.lines[80].layers[1].left >= frame.lines[80].layers[0].left);
    assert(frame.lines[80].layers[1].right <= frame.lines[80].layers[0].right);

    event::Queue queue;
    for (int i = 0; i < 16; ++i)
        assert(queue.push({event::EventType::KeyDown, event::Key::A}));
    assert(!queue.push({event::EventType::KeyDown, event::Key::B}));

    world.Respond({event::EventType::KeyDown, event::Key::Start});
    world.Respond({event::EventType::KeyDown, event::Key::L});
    world.Respond({event::EventType::KeyDown, event::Key::R});
    world.Tick();
    assert(world.diagnostics.mapId == 0);
    world.Respond({event::EventType::KeyUp, event::Key::Start});
    world.Respond({event::EventType::KeyUp, event::Key::L});
    world.Respond({event::EventType::KeyUp, event::Key::R});
    world.Tick();
    world.Respond({event::EventType::KeyDown, event::Key::Start});
    world.Respond({event::EventType::KeyDown, event::Key::L});
    world.Respond({event::EventType::KeyDown, event::Key::R});
    world.Tick();
    assert(world.diagnostics.mapId == 1);
    assert(world.diagnostics.currentSubsector == 0);
    world.Respond({event::EventType::KeyUp, event::Key::Start});
    world.Respond({event::EventType::KeyUp, event::Key::L});
    world.Respond({event::EventType::KeyUp, event::Key::R});
    world.Respond({event::EventType::KeyDown, event::Key::Up});
    for (int tick = 0; tick < 60; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(19));
    for (int tick = 0; tick < 4; ++tick) world.Tick();
    assert(world.camera.z == MapCoord::fromInteger(20));
    assert(world.diagnostics.currentSubsector == 1);
    assert(world.diagnostics.stackTransitions == 1);

    world.Respond({event::EventType::KeyUp, event::Key::Up});
    world.Respond({event::EventType::KeyDown, event::Key::Select});
    world.Tick();
    assert(world.camera.projection.verticalFov == angle90);
    world.Respond({event::EventType::KeyUp, event::Key::Select});
    world.Respond({event::EventType::KeyDown, event::Key::B});
    world.Tick();
    assert(world.camera.projection.pitch.raw() == 0x00b6);
    return 0;
}
