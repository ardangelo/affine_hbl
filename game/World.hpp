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
struct AffineRegisters {
    int16_t bg2Pa, bg2Pb, bg2Pc, bg2Pd;
    int32_t bg2X, bg2Y;
    int16_t bg3Pa, bg3Pb, bg3Pc, bg3Pd;
    int32_t bg3X, bg3Y;
};
struct WindowRegisters {
    uint16_t win0H, win1H, win0V, win1V, winIn;
};
struct RenderFrame {
    AffineRegisters affine[161];
    WindowRegisters window[161];
    uint8_t flags[161];
};
static_assert(sizeof(AffineLayerLine) == 12);
static_assert(sizeof(AffineRegisters) == 32);
static_assert(offsetof(AffineRegisters, bg2X) == 8);
static_assert(offsetof(AffineRegisters, bg3Pa) == 16);
static_assert(offsetof(AffineRegisters, bg3X) == 24);
static_assert(sizeof(WindowRegisters) == 10);
static_assert(offsetof(WindowRegisters, winIn) == 8);
static_assert(offsetof(RenderFrame, window) == sizeof(AffineRegisters) * 161);
static_assert(offsetof(RenderFrame, flags) ==
              sizeof(AffineRegisters) * 161 + sizeof(WindowRegisters) * 161);

constexpr uint8_t renderLeft(const RenderFrame& frame, uint16_t row, uint8_t layer) {
    const uint16_t packed = layer == 0
        ? frame.window[row].win1H : frame.window[row].win0H;
    return uint8_t(packed >> 8);
}
constexpr uint8_t renderRight(const RenderFrame& frame, uint16_t row, uint8_t layer) {
    const uint16_t packed = layer == 0
        ? frame.window[row].win1H : frame.window[row].win0H;
    return uint8_t(packed);
}
constexpr AffineLayerLine renderLayer(const RenderFrame& frame,
                                      uint16_t row, uint8_t layer) {
    const auto& affine = frame.affine[row];
    return layer == 0
        ? AffineLayerLine{
            affine.bg2Pa, renderLeft(frame, row, layer),
            renderRight(frame, row, layer), affine.bg2X, affine.bg2Y}
        : AffineLayerLine{
            affine.bg3Pa, renderLeft(frame, row, layer),
            renderRight(frame, row, layer), affine.bg3X, affine.bg3Y};
}
inline void setRenderLayer(RenderFrame& frame, uint16_t row, uint8_t layer,
                           const AffineLayerLine& value) {
    auto& affine = frame.affine[row];
    const uint16_t packed = uint16_t(uint16_t(value.left) << 8 | value.right);
    if (layer == 0) {
        affine.bg2Pa = value.PA;
        affine.bg2Pb = affine.bg2Pc = affine.bg2Pd = 0;
        affine.bg2X = value.X;
        affine.bg2Y = value.Y;
        frame.window[row].win1H = packed;
    } else {
        affine.bg3Pa = value.PA;
        affine.bg3Pb = affine.bg3Pc = affine.bg3Pd = 0;
        affine.bg3X = value.X;
        affine.bg3Y = value.Y;
        frame.window[row].win0H = packed;
    }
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


bool clipAffineRows(uint8_t& first, uint8_t& last,
                    int64_t intercept, int64_t step, bool strictPositive);
bsp::SectorId locateSector(const bsp::MapData&, MapCoord y, MapCoord z);
uint16_t rasterizeView(const bsp::MapData&, const Camera&, bsp::SectorId,
                       RenderFrame&);
struct RendererDiagnostics {
    uint16_t frame;
    uint16_t currentSector;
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
static_assert(sizeof(RendererDiagnostics) == 22);

class World {
    bsp::SectorId currentSector_;
    uint16_t heldKeys_;
    uint16_t previousHeldKeys_;
    uint16_t baselineStackHash_;
    void reset();

public:
    Camera camera;
    RendererDiagnostics diagnostics;

    World();
    bool Respond(const event::Event& event);
    void Tick();
    void Render(RenderFrame& frame);
};
