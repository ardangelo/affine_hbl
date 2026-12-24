// Linked against temporary generated headers by tools.test_profiles.
#include "game/World.hpp"
#include "game/play/Follow.hpp"
#include "game/play/PlayerAnimation.hpp"
#include "game/level/SpatialQuery.hpp"
#include "game/level/Level.hpp"
#include "game/assets/SurfaceTextures.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

int main() {
    if constexpr (profile::rooms == 1) {
        World world;
        play::Player player{};
        play::Movement cfg{};
        auto& actor = world.actor(0);
        assert(!player.bind(world, bsp::InvalidId, cfg));
        if constexpr (level::covers.count == 2) {
            assert(player.bind(world,0,cfg) && player.cover && player.canVault);
            cfg.body.height = 2500;
            world.Tick(player,cfg,{});
            assert(player.cover && !player.canVault);
            cfg.body.height = 1088;
            play::PlayerCommand vault{};
            vault.action = true;
            for (int i = 0; i < play::VaultTicks; ++i) world.Tick(player,cfg,vault);
            assert(actor.z.raw() == 1984 && actor.y.raw() == -1280);
            for (int i = 0; i < 6; ++i) world.Tick(player,cfg,{0,1});
            assert(!player.cover && player.canVault);
            for (int i = 0; i < play::VaultTicks; ++i) world.Tick(player,cfg,vault);
            world.Tick(player,cfg,{});
            assert(player.cover && !player.canVault);
        } else {
            assert(!player.bind(world,0,cfg)); // Floating decorative prop.
            actor.y = MapCoord::fromRaw(spatial::sample(0,actor.z.raw()-128,actor.z.raw()+128).floor);
            assert(player.bind(world,0,cfg) && !player.cover && !player.canVault);
        }
        play::Follow follow{};
        play::FollowConfig lens{};
        lens.normal.shoulder = -128;
        assert(follow.update(world,player,cfg,lens,true));
        assert(world.camera.x.raw() == -128 && world.camera.z < actor.z);
        // A single held pose also works without a separate shoulder type.
        constexpr play::Character simple{0,0,{},{},{},0,0,0,0,0};
        static_assert(simple.valid());
        player.zoom = cfg.zoomTicks;
        play::animate(world,player,cfg,simple,false,0);
        assert(!player.close && actor.active && actor.state == 0 && world.spritePlan.subject == 0);
        actor.velocityX = WorldX::fromRaw(32);
        auto before = actor.y;
        for (int i = 0; i < 4; ++i) world.Tick(player,cfg,{0,1});
        assert(actor.x.raw() == 0 && actor.y < before);
    }
    // Each gate must select the right arm, including in reverse at merges.
    for (const auto& g : level::runtime.openings) {
        const auto from = level::runtime.linedefs[g.linedef].frontSector;
        int mid = (g.bottom + g.top) / 2;
        spatial::Point a{0,mid,g.z-8,from}, b{0,mid,g.z+8,g.next};
        assert(spatial::clearSegment(a,b) && spatial::clearSegment(b,a));
        constexpr spatial::Body body{16,32,16,16};
        assert(spatial::fits(a,body) && spatial::fits(b,body));
        b.x = g.right;
        assert(!spatial::fits(b,body));
        if constexpr (profile::forks && profile::rooms == 4) {
            a.y = g.bottom;
            assert(spatial::step(a,body,0,16) && a.sector == g.next);
            assert(spatial::step(a,body,0,-16) && a.sector == from);
        }
    }
    if constexpr (profile::forks) {
        World w;
        RenderFrame frame{};
        LightingFrame light{};
        MapDepthFrame depth{};
        ObjFrame obj{};
        PaletteFrame pal{};
        static uint32_t pixels[240 * 160];
        // Alternate persistent pages just like the display loop. A new
        // position must invalidate both the aperture and projection caches.
        static ObjFrame pages[2];
        static uint32_t cold[240 * 160];
        int index = 0;
        for (int x : {0, 512, -512, 0}) {
            for (int pitch : {-3600, 0, -1800, 1800, 3600, 0}) {
                for (auto fov : {angle30, angle60, angle90}) {
                    w.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(-512),
                              MapCoord::fromRaw(profile::firstZ + 768), SignedAngle{int16_t(pitch)}, fov);
                    auto& warm = pages[index++ & 1];
                    w.Render(frame, light, depth, &warm);
                    buildLightingOutput(light, pal);
                    renderSoftwareFrame(frame, pal, warm, pixels);
                    ObjFrame fresh{};
                    w.Render(frame, light, depth, &fresh);
                    buildLightingOutput(light, pal);
                    renderSoftwareFrame(frame, pal, fresh, cold);
                    assert(!std::memcmp(pixels, cold, sizeof(cold)));
                }
            }
        }
        if constexpr (profile::rooms == 5) {
            for (int x : {-384, 0, 384}) {
                w.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(-2 * 256), MapCoord::fromRaw(-10 * 256),
                          SignedAngle{}, angle60);
                w.Render(frame, light, depth, &obj);
                assert(obj.portal.tileCount() == 24);
                assert(obj.entrances[1].end && obj.entrances[2].end);
                for (int i : {1, 2}) {
                    const auto& page = profile::pages[i];
                    const auto& entry = obj.entrances[i];
                    int count = 0;
                    for (int j = entry.first; j < entry.end; ++j) {
                        int y = (frame.affine[j].bg3Y >> 8) - page.area.top;
                        if (unsigned(y) >= unsigned(page.area.height())) continue;
                        auto* pixels = reinterpret_cast<const uint8_t*>(obj.portal.words);
                        const int tile = page.base + (y / 8) * 2 + 1;
                        const int tint = pixels[tile * 64 + (y & 7) * 8] & 240;
                        if (tint == profile::chambers[4].wall || tint == profile::chambers[4].flat)
                            ++count;
                    }
                    assert(count > 0);
                }
            }
            puts("nested fork and merge passed");
            return 0;
        }
        unsigned simultaneous = 0;
        for (int x : {-640, 0, 640})
            for (int pitch : {-2600, 0, 2600})
                for (int y : {-6, -2, 2}) {
                    w.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(y * 256),
                              MapCoord::fromRaw(6 * 256), SignedAngle{int16_t(pitch)}, angle60);
                    w.Render(frame, light, depth, &obj);
                    assert(w.diagnostics.currentSector == 0);
                    buildLightingOutput(light, pal);
                    renderSoftwareFrame(frame, pal, obj, pixels);
                    if (!obj.entrances[2].end || !obj.entrances[3].end) continue;
                    assert(obj.portal.tileCount() == 24);
                    for (unsigned g : {2, 3}) {
                        const auto& a = obj.entrances[g];
                        assert(a.first < a.end);
                        const auto& page = profile::pages[g];
                        for (int j = a.first; j < a.end; ++j) {
                            const int v = (frame.affine[j].bg3Y >> 8) - page.area.top;
                            if (unsigned(v) >= unsigned(page.area.height())) continue;
                            const int tile = page.base + (v >> 3) * 2;
                            assert(obj.portal.words[tile * 16 + (v & 7) * 2] != 0);
                        }
                        for (int j = a.first; j < a.end; ++j)
                            assert(light.rows[j].back.room ==
                                   level::linedefs[level::openings[g].linedef].frontSector);
                    }
                    ++simultaneous;
                }
        assert(simultaneous);
        // A single actor in the merged chamber must be admitted along
        // either arm. Closing that specific cut leaves the other open.
        for (int y : {-7, 3}) {
            w.SetView(WorldX{}, MapCoord::fromRaw(y * 256), MapCoord::fromRaw(6 * 256), SignedAngle{},
                      angle60);
            w.Render(frame, light, depth, &obj);
            Mobj actors[MaxMobjs]{};
            assert(play::SpawnMobj(level::runtime, actors[0], level::mapThings[3]));
            actors[0].y = MapCoord::fromRaw((y - 1) * 256);
            SpriteDiagnostics counts{};
            const int gate = level::openings[0].bottom == 0 ? int(y < 0) : int(y > 0);
            auto test = [&](int closed) {
                auto copy = obj;
                copy.entrances[closed] = {};
                emitActors(level::runtime, w.camera, actors, frame, light, depth, copy, counts, false);
                return counts.admittedObjects;
            };
            assert(test(1 - gate) == 1);
            assert(test(gate) == 0);
        }
        for (auto& probe : level::probes)
            assert(locateSector(level::runtime, MapCoord::fromRaw(probe.y),
                                MapCoord::fromRaw(probe.z)) == probe.expectSector);
        printf("fork and merge, %u simultaneous views\n", simultaneous);
        return 0;
    }
#if EXPECTED > 4
    static_assert(!profile::compact);
    World w;
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    PaletteFrame palette{};
    static uint32_t pixels[240 * 160];
#if DENSE
    // Compare one urn issued normally and against a nearly full scanline.
    // The latter must reproduce the affine samples without another matrix.
    static_assert(level::runtime.mapThings.count == MaxMobjs);
    Mobj actors[MaxMobjs]{};
    assert(play::SpawnMobj(level::runtime, actors[0], level::mapThings[3]));
    actors[0].x = WorldX{};
    static uint32_t reference[240 * 160];
    for (int pitch : {-1000, 0, 1000}) {
        w.SetView(WorldX{}, MapCoord{}, MapCoord::fromRaw(6 * 256), SignedAngle{int16_t(pitch)}, angle90);
        w.Render(frame, light, depth, &obj);
        assert(w.spriteDiagnostics.activeMobjs == MaxMobjs);
        assert(w.spriteDiagnostics.peakCycles <= ObjScanlineCycles);
        buildLightingOutput(light, palette);
        for (int spare : {200, 16, 7}) {
            ObjFrame isolated{};
            isolated.wallCycles = ObjScanlineCycles - spare;
            SpriteDiagnostics stats{};
            emitActors(level::runtime, w.camera, actors, frame, light, depth, isolated, stats, false);
            assert(stats.peakCycles <= ObjScanlineCycles);
            if (spare == 7) {
                assert(stats.lineDrops == 1 && !stats.entries && !stats.fragmentBytes);
                continue;
            }
            assert(stats.admittedObjects == 1 && stats.matrices == (spare == 200));
            renderSoftwareFrame(frame, palette, isolated, pixels);
            if (spare == 200)
                std::memcpy(reference, pixels, sizeof(pixels));
            else
                assert(!std::memcmp(reference, pixels, sizeof(pixels)));
        }
    }
    puts("32 actors, exact crowded scanlines and rollback passed");
#endif
    // Exercise every immutable source row, including evictions in both
    // directions and the ceiling's inverted V. Compare to the authored atlas.
    if constexpr (profile::streamSlots) {
        using namespace generated::assets;
        for (int pass : {0, 1})
            for (unsigned i = 0; i < profile::rooms; ++i) {
                const unsigned room = pass ? profile::rooms - i - 1 : i;
                const auto& c = profile::chambers[room];
                if (!c.width) continue;
                for (int j = 0; j < 192; ++j) {
                    const auto* row = textures::pixels() + c.cache + c.width * j;
                    textures::ensureRow(room, row);
                    // The fixture authors its gate, floor and ceiling list in reverse.
                    const auto& mat = level::materials[3 * (profile::rooms - room) - 1 - j / 64];
                    const unsigned v = mat.v0 + (j >= 128 ? 191 - j : j % 64);
                    for (int x = 0; x < c.width; ++x) {
                        const unsigned u = mat.u0 + x;
                        const auto id = tilemap[v / 8 * affineMapSize + u / 8] + (v / 64) * 256;
                        assert(row[x] == (tiles[id * 64 + v % 8 * 8 + u % 8] & 15));
                    }
                }
            }
    }
    unsigned pages = 0;
    for (int pass : {0, 1})
        for (int j = 0; j < EXPECTED; ++j) {
            int room = pass ? EXPECTED - 1 - j : j;
            const auto& end = level::vertices[level::linedefs[profile::endLines[room]].v0];
            for (int x : {-512, 0, 512}) {
                w.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(end.y + 2 * 256),
                          MapCoord::fromRaw(end.z - 768), SignedAngle{int16_t(x * 4)}, angle60);
                w.Render(frame, light, depth, &obj);
                assert(w.diagnostics.currentSector == room);
                assert(obj.portal.tileCount() <= 48);
                if (obj.portal.tileCount()) {
                    ++pages;
                    assert(obj.portal.view == PortalFrame::Graph);
                    const auto* data = reinterpret_cast<const uint8_t*>(obj.portal.words);

                    if (!DENSE && EXPECTED == 8 && !room && !x) {
                        // The lower center ray crosses three inline gates.
                        assert(data[64 + 6 * 8] == (profile::chambers[3].flat | 7));
                    }
                }
                buildLightingOutput(light, palette);
                renderSoftwareFrame(frame, palette, obj, pixels);
            }
        }
    assert(pages);
    printf("%d rooms, %u graph pages\n", EXPECTED, pages);
#elif WIDE
    World w;
    for (auto fov : {angle30, angle60}) {
        RenderFrame frame{};
        LightingFrame light{};
        MapDepthFrame depth{};
        ObjFrame obj{};
        w.SetView(WorldX{}, MapCoord{}, MapCoord::fromRaw((fov == angle30 ? 6 : 11) * 256),
                  SignedAngle{}, fov);
        w.Render(frame, light, depth, &obj);
        const int width = obj.portal.aperture().width();
        const bool reduced = obj.portal.view == PortalFrame::Reduced;
        const int y = reduced ? 10 : 21;
        // These rays cross the last gate and hit different sides. Right
        // elevations are mirrored. The two fixtures swap the sheet halves.
        auto index = [&](int x) {
            int tile = (y >> 3) * (width >> 3) + (x >> 3);
            int c = reinterpret_cast<uint8_t*>(obj.portal.words)[tile * 64 + (y & 7) * 8 + (x & 7)];
            assert((c & 240) == profile::lastWall);
            return c & 15;
        };
        assert(width == (EXPECTED == 3 ? 64 : reduced ? 16 : 32));
        assert(index(0) == (EXPECTED == 3 ? 10 : reduced ? 12 : 13));
        assert(index(width / 2) == EXPECTED + 1);
        assert(index(width - 1) == (EXPECTED == 3 ? 13 : 10 + int(reduced)));
    }
    printf("%d rooms, patterned terminal sides passed\n", EXPECTED);
#elif EXPECTED == 0
    World w;
    Mobj m{};
    assert(play::SpawnMobj(level::runtime, m, level::mapThings[0]));
    for (int i = 0; i < 64; ++i) play::TickMobj(level::runtime, m);
    assert(m.x.raw() == 8 * 256);
    play::TickMobj(level::runtime, m);
    assert(m.x.raw() == 8 * 256 - 8);
    for (int z : {1, 5, 10}) {
        RenderFrame frame{};
        LightingFrame light{};
        MapDepthFrame depth{};
        ObjFrame obj{};
        PaletteFrame pal{};
        w.SetView(WorldX{}, MapCoord::fromRaw(-7 * 256), MapCoord::fromRaw(z * 256), SignedAngle{},
                  angle60);
        w.Render(frame, light, depth, &obj);
        buildLightingOutput(light, pal);
        assert(pal.gateLevels[0] == 15 + z);
    }
    puts("full-height riser and local patrol passed");
#else
    static_assert(profile::rooms == EXPECTED);
    static_assert(profile::forks || profile::routeCount == EXPECTED * (EXPECTED - 1) / 2);
    static_assert(profile::firstZ == 3 * 256);
    World w;
    // Each fixture uses a unique color per room and a reversed face list.
    // Inspect the unpacked cache, independent of its physical block order.
    for (int rank = 0; rank < profile::rooms; ++rank) {
        assert(((textures::elevation(rank, 0)[0] >> textures::shift(rank, 0)) & 15) == 10 - rank);
        if (rank >= 2) {
            const auto offset =
                rank == profile::rooms - 1 ? profile::lastOffset : profile::middleOffset;
            const int width = rank == profile::rooms - 1 ? profile::lastWidth : profile::middleWidth;
            assert(textures::pixels()[offset] == rank + 2);
            const unsigned flat = textures::pixels()[offset + width * 64];
            assert((flat & 15) == unsigned(10 - rank));
            assert((profile::packedFlats ? flat >> 4 : textures::pixels()[offset + width * 128]) ==
                   unsigned(10 - rank));
        }
    }
    RenderFrame frame{};
    LightingFrame light{};
    MapDepthFrame depth{};
    ObjFrame obj{};
    PaletteFrame pal{};
    static uint32_t pixels[160 * 240];
    unsigned routes = 0, walls = 0, actors = 0;
    const Angle angles[] = {angle30, angle60, angle90};
    int start = profile::firstZ;
    for (int i = 0; i < profile::rooms; ++i) {
        for (int x : {0, -7 * 256, 7 * 256})
            for (auto fov : angles) {
                for (int z = start + 128; z < profile::ends[i]; z += 384) {
                    w.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(0), MapCoord::fromRaw(z),
                              SignedAngle{int16_t(x < 0 ? -2400
                                                  : x   ? 2400
                                                        : 0)},
                              fov);
                    w.Tick();
                    w.Render(frame, light, depth, &obj);
                    assert(w.diagnostics.currentSector == i);
                    assert(obj.portal.tileCount() <= PortalFrame::capacity);
                    assert(obj.entryCount <= MaxObjEntries && obj.matrixCount <= MaxObjAffineMatrices);
                    // A solid end wall can pass behind the near clip.
                    if (!x && (profile::ends[i] - z) * 256 >= w.camera.projection.focalDistance)
                        assert(w.diagnostics.primaryHits + w.diagnostics.secondaryHits);
                    for (unsigned byte = 0; byte < obj.portal.tileCount() * 64; ++byte)
                        assert(reinterpret_cast<const uint8_t*>(obj.portal.words)[byte] & 15);
                    routes |= 1u << obj.portal.view;
                    walls += obj.wallWordCount;
                    actors += obj.actorCount;
                    buildLightingOutput(light, pal);
                    renderSoftwareFrame(frame, pal, obj, pixels);
                }
            }
        start = profile::ends[i];
    }
    printf("%d rooms, portal mask %x, %u wall words, %u actor entries\n", profile::rooms, routes, walls,
           actors);
    fflush(stdout);
    assert(walls && actors);
    if (profile::hasTerminal) assert(routes & (1u << PortalFrame::Terminal));
    if (profile::nested) assert(routes & (1u << PortalFrame::Full));
    if (profile::reduced.tiles()) assert(routes & (1u << PortalFrame::Reduced));
#endif
}
