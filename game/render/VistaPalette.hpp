#pragma once

#include "Lighting.hpp"
#include "game/level/Level.hpp"

// Eight steps from the lit palette to luma. Packed red and blue have
// five spare bits between them, enough to interpolate both at once.
__attribute__((always_inline)) constexpr uint16_t washed(unsigned color,unsigned amount) {
    if (!amount) return color;
#ifdef SHOP_ELBOW
    // The seven doorway shades occupy the free half of the page key.
    if (amount>8) {
        const unsigned gain=15-amount;
        return (((color&0x7c1f)*gain>>3)&0x7c1f) | (((color&0x3e0)*gain>>3)&0x3e0);
    }
#endif
    const unsigned green=(color>>5)&31;
    const unsigned gray=((color&31)+2*green+(color>>10)+2)>>2;
    const unsigned neutral=gray*amount+4;
    const unsigned rb=((color&0x7c1f)*(8-amount)+neutral*1025)>>3;
    return (rb&0x7c1f) | (((green*(8-amount)+neutral)>>3)<<5);
}
#include "game/generated/demo_assets.gen.hpp"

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
    if (index>=32 && index<192 && !(index&15)) return generated::assets::skyPalette[(index>>4)-2];
    if (index>112 && index<127) return generated::assets::shopPalette[index-112];
#endif
    return shadeIndex(index, profile::paletteLevels[index >> 4]);
}

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
// Only the scenery OBJ bank changes temperature. Keep hands and beam
// highlights independent of the market lamps. Table rows contain one
// complete hardware palette, so one short DMA handles a change of zone.
struct ShopLamps {
    uint16_t ramp[14][16][16]{};
    static constexpr unsigned rgb(unsigned r,unsigned g,unsigned b) {
        return r|(g<<5)|(b<<10);
    }
    constexpr ShopLamps() {
        constexpr unsigned cafe[]={
            0,rgb(2,2,2),rgb(4,3,3),rgb(7,5,4),rgb(9,7,5),rgb(13,10,7),
            rgb(17,14,10),rgb(21,18,14),rgb(24,22,17),rgb(31,29,25),
            rgb(4,12,14),rgb(7,21,20),rgb(21,31,26),
            rgb(15,4,3),rgb(26,9,5),rgb(31,22,12)};
        constexpr unsigned stalls[]={
            0,rgb(1,2,2),rgb(2,4,4),rgb(4,7,7),rgb(5,9,9),rgb(6,12,12),
            rgb(10,16,15),rgb(15,20,18),rgb(21,24,22),rgb(27,29,27),
            rgb(2,13,16),rgb(6,22,23),rgb(23,31,29),
            rgb(16,4,3),rgb(27,8,4),rgb(31,20,6)};
        constexpr unsigned ice[]={
            0,rgb(1,2,3),rgb(3,5,6),rgb(5,8,9),rgb(8,11,12),rgb(11,15,16),
            rgb(16,20,20),rgb(22,24,23),rgb(26,28,26),rgb(31,31,28),
            rgb(2,9,17),rgb(6,18,26),rgb(21,30,31),
            rgb(10,6,4),rgb(23,12,6),rgb(31,24,13)};
        for (int i=1;i<14;++i) for(int j=0;j<16;++j) {
            const int a=i<6 ? generated::assets::roomPalette[j] : i<10 ? cafe[j] : stalls[j];
            const int b=i<6 ? cafe[j] : i<10 ? stalls[j] : ice[j];
            const int f=i<6 ? i-1 : i<10 ? i-5 : i-9;
            int ink=0;
            for(int k=0;k<15;k+=5)
                ink|=((((a>>k&31)*(4-f)+(b>>k&31)*f)+2)>>2)<<k;
            for (int w=0;w<16;++w) ramp[i][w][j]=washed(ink,w);
        }
    }
};
inline constexpr ShopLamps shopLamps{};
#endif
