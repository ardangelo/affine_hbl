#pragma once

#include "Lighting.hpp"

// Eight steps from the lit palette to luma. Packed red and blue have
// five spare bits between them, enough to interpolate both at once.
__attribute__((always_inline)) constexpr uint16_t washed(unsigned color,unsigned amount) {
    if (!amount) return color;
    const unsigned green=(color>>5)&31;
    const unsigned gray=((color&31)+2*green+(color>>10)+2)>>2;
    const unsigned neutral=gray*amount+4;
    const unsigned rb=((color&0x7c1f)*(8-amount)+neutral*1025)>>3;
    return (rb&0x7c1f) | (((green*(8-amount)+neutral)>>3)<<5);
}
#include "game/generated/demo_assets.gen.hpp"
#include "game/level/Level.hpp"

// The live gates and the software compositor share one 15-color ramp.
constexpr uint16_t shadeIndex(unsigned index, unsigned level) {
    const unsigned rgb = generated::assets::palette[index & 15];
    const auto shade = [=](unsigned v) { return ((v & 31) * level + 15) / 31; };
    return shade(rgb) | (shade(rgb >> 5) << 5) | (shade(rgb >> 10) << 10);
}
struct GateShades {
    uint16_t colors[32][16]{};
    constexpr GateShades() {
        for (unsigned l = 0; l < 32; ++l)
            for (unsigned c = 1; c < 16; ++c)
                colors[l][c] = shadeIndex(c, l);
    }
};
inline constexpr GateShades gateShades;
constexpr uint16_t backgroundColor(unsigned index) {
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    // The roof and concrete share bank 7 with the animated sign at 127.
    // Keep these shades inside the same damage ramp as the indoor tiles.
    static_assert(profile::paletteLevels[7]==0 && generated::assets::cycleIndex==127);
    if (index>112 && index<127) return generated::assets::shopPalette[index-112];
#endif
    return shadeIndex(index, profile::paletteLevels[index >> 4]);
}
