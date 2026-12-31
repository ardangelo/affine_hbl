#pragma once
#include "Renderer.hpp"

namespace frames {
#ifndef SHOP_LONGPLAY
extern RenderFrame buffers[2];
#endif
extern LightingFrame lightingBuffers[2];
struct Pages {
    ObjFrame objects[2];
    MapDepthFrame depth[2];
    PaletteFrame palettes[2];
#ifdef SYS_GBA
    // Uploaded once on publication. Repeated VBlanks only rearm the
    // display hardware, so the next build owns the entire staging area.
    uint32_t fragments[FragmentWords];
#ifdef SHOP_LONGPLAY
    // The full skyline and wall streams retire at the same point as
    // the plane atlas, before the first HBlank can see either page.
    RenderFrame buffers[2];
#endif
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
#ifdef SHOP_LONGPLAY
static_assert(sizeof(Pages)==generated::assets::shopPageBytes+2*sizeof(RenderFrame));
static_assert(sizeof(Storage)==sizeof(Pages));
inline constexpr auto& buffers=storage.live.buffers;
// Actors can overwrite the entire staging area once scenery is complete.
// Most frames leave the tail untouched, avoiding a VBlank refill.
inline constexpr unsigned scaleStart=FragmentWords-(1537+1)/2;
inline constexpr auto scaleCache=storage.live.fragments+scaleStart;
extern bool discardedFragments;
#endif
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
