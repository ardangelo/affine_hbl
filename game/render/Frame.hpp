#pragma once
#include <cstddef>
#include <cstdint>

// Published hardware layout. Slot 160 terminates the final HBlank transfer.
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
inline constexpr uint8_t LightingLevelCount = 32;
inline constexpr uint8_t LightingPaletteColors = 11;
inline constexpr uint8_t InvalidLightingGroup = 3;
// With BG3 disabled, its unused light level carries the front layer's
// mosaic flag in the same key as the rest of the per-row DMA settings.
inline constexpr uint8_t FrontMosaic = 0x80;
struct alignas(2) LayerLighting {
    uint8_t group : 2;
    uint8_t bank : 2;
    uint8_t room : 4;
    uint8_t lightLevel;
};
struct alignas(4) LightingLine {
    LayerLighting front;
    LayerLighting back;
};
struct alignas(4) LightingFrame {
    LightingLine rows[161];
};
struct PaletteLine {
    uint16_t colors[LightingPaletteColors];
};
struct BackgroundControls {
    uint16_t front, back;
};
struct EffectLine {
    uint16_t blendControl;
    uint16_t blendAlpha;
    uint16_t blendY;
};
struct EffectFrame {
    EffectLine rows[161];
};
struct PaletteFrame {
    // Preserve the published frame size. DMA1 now streams BG2CNT/BG3CNT
    // from a contiguous prefix. VBlank updates the active gate banks.
    BackgroundControls controls[161];
    uint8_t gateLevels[4];
    // The DMA2 stream travels with the same palette index as DMA1.
    EffectFrame effects;
    // Private history lives beyond all DMA streams. Page stride is only
    // halfword aligned, so either page can require a two-byte adjustment.
    alignas(2) unsigned char reserved[2 * (161 * (LightingPaletteColors - 5) - 2)];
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
static_assert(sizeof(LayerLighting) == 2);
static_assert(sizeof(LightingLine) == 4);
static_assert(sizeof(LightingFrame) == sizeof(LightingLine) * 161);
static_assert(sizeof(PaletteLine) == LightingPaletteColors * sizeof(uint16_t));
static_assert(offsetof(PaletteFrame, controls) == 0);
static_assert(offsetof(PaletteFrame, gateLevels) == 644);
static_assert(offsetof(PaletteFrame, effects) == 648);
static_assert(sizeof(PaletteFrame) == sizeof(PaletteLine) * 161);
static_assert(sizeof(EffectLine) == 3 * sizeof(uint16_t));
static_assert(offsetof(EffectLine, blendAlpha) == 2);
static_assert(offsetof(EffectLine, blendY) == 4);
static_assert(sizeof(EffectFrame) == sizeof(EffectLine) * 161);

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
__attribute__((always_inline)) inline void setRenderLayer(AffineRegisters& affine,
                                                          WindowRegisters& window,
                                                          uint8_t layer,
                                                          const AffineLayerLine& value) {
    const uint16_t packed =
        uint16_t(uint16_t(value.left) << 8 | value.right);
    if (layer == 0) {
        affine.bg2Pa = value.PA;
        affine.bg2X = value.X;
        affine.bg2Y = value.Y;
        window.win1H = packed;
    } else {
        affine.bg3Pa = value.PA;
        affine.bg3X = value.X;
        affine.bg3Y = value.Y;
        window.win0H = packed;
    }
}
constexpr uint16_t darkenColor(uint16_t color, uint8_t darkness) {
    const uint8_t amount = darkness < 16 ? darkness : 16;
    const uint16_t red = color & 31u;
    const uint16_t green = (color >> 5) & 31u;
    const uint16_t blue = (color >> 10) & 31u;
    return uint16_t(
        (red - ((red * amount) >> 4)) |
        (green - ((green * amount) >> 4)) << 5 |
        (blue - ((blue * amount) >> 4)) << 10);
}
constexpr uint16_t applyLightingEffect(uint16_t color, uint8_t layer,
                                       const EffectLine& effect) {
    const uint16_t target = uint16_t(1u << (2u + layer));
    return (effect.blendControl & 0x00c0u) == 0x00c0u &&
           (effect.blendControl & target) != 0
        ? darkenColor(color, uint8_t(effect.blendY))
        : color;
}

void buildLightingOutput(const LightingFrame&, PaletteFrame&);
void updateLightingOutput(
    const LightingFrame&, const LightingFrame&,
    PaletteFrame&);
void initializeFrameConstants(RenderFrame&);

struct MapDepthLine {
    int32_t frontQ16;
    int32_t backQ16;
};

struct MapDepthFrame {
    MapDepthLine rows[161];
};

static_assert(sizeof(MapDepthFrame) == sizeof(MapDepthLine) * 161);
