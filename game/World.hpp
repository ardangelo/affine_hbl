#pragma once

#include <cstddef>
#include <cstdint>

#include "BSP.hpp"
#include "event.hpp"
#include "math/Angle.hpp"
#include "math/Fp.hpp"

struct AffineLayerLine {
    int16_t PA;
    uint8_t left, right;
    int32_t X, Y;
};
struct RenderLine {
    AffineLayerLine layers[2];
    uint16_t win0H, win1H, winIn, flags;
};
struct RenderFrame { RenderLine lines[160]; };
static_assert(sizeof(AffineLayerLine) == 12);
static_assert(offsetof(AffineLayerLine, X) == 4);
static_assert(sizeof(RenderLine) == 32);
static_assert(sizeof(RenderFrame) == 5120);

constexpr int hblankPublishedRow(uint16_t vcount) {
    return vcount <= 158 ? int(vcount) + 1 : -1;
}

struct Projection {
    int32_t focalDistance;
    int32_t forwardY, forwardZ;
    int32_t upY, upZ;
    Angle verticalFov;
    SignedAngle pitch;

    Projection();
    void setVerticalFov(Angle fov);
    void setPitch(SignedAngle angle);
};

struct Camera {
    WorldX x;
    MapCoord y, z;
    Projection projection;
};

struct RasterHit {
    RayScale lambda;
    TextureCoord localV;
    bsp::LinedefId linedef;
    bsp::SegId seg;
    bsp::SidedefId sidedef;
    bool valid;
    uint8_t reserved;
};
struct RasterRow { RasterHit layers[2]; };
static_assert(sizeof(RasterHit) == 16);
static_assert(sizeof(RasterRow) == 32);

bsp::SubsectorId locateSubsector(const bsp::MapData&, MapCoord y, MapCoord z);
void rasterizeView(const bsp::MapData&, const Camera&, bsp::SubsectorId,
                   RasterRow (&rows)[160]);

struct RendererDiagnostics {
    uint16_t frame;
    uint16_t mapId;
    uint16_t currentSubsector;
    uint16_t primaryHits;
    uint16_t secondaryHits;
    uint16_t emptyRows;
    uint16_t rejectedHits;
    uint16_t compositionConflicts;
    uint16_t stackTransitions;
    uint16_t verticalFov;
    int16_t pitch;
    uint16_t reserved;
};
static_assert(sizeof(RendererDiagnostics) == 24);

class World {
    const bsp::MapData* map_;
    uint16_t mapId_;
    bsp::SubsectorId currentSubsector_;
    uint16_t heldKeys_;
    uint16_t previousHeldKeys_;
    uint16_t baselineStackHash_;

public:
    Camera camera;
    RendererDiagnostics diagnostics;

    World();
    void loadMap(uint16_t mapId);
    bool Respond(const event::Event& event);
    void Tick();
    void Render(RenderFrame& frame);
    const bsp::MapData& map() const { return *map_; }
};
