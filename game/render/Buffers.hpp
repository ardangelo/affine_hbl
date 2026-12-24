#pragma once
#include "Renderer.hpp"

namespace frames {
extern RenderFrame buffers[2];
extern LightingFrame lightingBuffers[2];
struct Pages {
    ObjFrame objects[2];
    MapDepthFrame depth[2];
    PaletteFrame palettes[2];
#ifdef SYS_GBA
    // Uploaded once on publication. Repeated VBlanks only rearm the
    // display hardware, so the next build owns the entire staging area.
    uint32_t fragments[FragmentWords];
#endif
};
#ifdef SYS_GBA
// World construction extracts the CPU textures first. Video initialization
// consumes the remaining streams before beginning the lifetime of live.
union Storage {
    generated::assets::BootGraphics boot;
    Pages live;
};
#else
struct Storage {
    Pages live;
};
#endif
extern Storage storage;
extern uint8_t paletteLightingReadyMask;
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
