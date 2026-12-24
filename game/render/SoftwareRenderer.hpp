#pragma once

#include <cstdint>

struct RenderFrame;
struct PaletteFrame;
struct ObjFrame;

void renderSoftwareFrame(const RenderFrame&, const PaletteFrame&,
                         const ObjFrame&,
                         uint32_t (&pixels)[240 * 160]);
