#pragma once
#include "Renderer.hpp"

namespace frames {
extern RenderFrame buffers[2];
extern LightingFrame lightingBuffers[2];
extern ObjFrame objBuffers[2];
extern MapDepthFrame depthBuffers[2];
extern LightingFrame paletteLightingBuffers[2];
extern uint8_t paletteLightingReadyMask;
extern PaletteFrame paletteBuffers[2];
extern EffectFrame effectBuffers[2];
extern uint8_t buildIndex;
extern uint8_t displayIndex;
extern uint8_t paletteDisplayIndex;
}
inline void swapFrameIndices(uint8_t& build, uint8_t& display) {
    const uint8_t previousDisplay = display;
    display = build;
    build = previousDisplay;
}
extern "C" RendererDiagnostics rendererDiagnostics;
extern "C" SpriteDiagnostics spriteDiagnostics;
