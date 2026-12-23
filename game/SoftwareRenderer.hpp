#pragma once

#include <cstdint>

struct RenderFrame;
struct PaletteFrame;
struct EffectFrame;
struct ObjFrame;

void renderSoftwareFrame(const RenderFrame&, const PaletteFrame&,
                         const EffectFrame&, const ObjFrame&,
                         uint32_t (&pixels)[240 * 160]);
