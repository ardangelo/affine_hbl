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
#ifndef SHOP_EXPOSURE
// OBJ banks 2..10 belong to opaque scenery during gameplay. Apply the
// lamp transition, side lighting and damage in that order. Restore the
// inspection banks together when leaving the folded view.
#else
// Only the scenery OBJ bank changes temperature. Keep hands and beam
// highlights independent of the market lamps. Table rows contain one
// complete hardware palette, so one short DMA handles a change of zone.
#endif
struct ShopLamps {
#ifndef SHOP_EXPOSURE
    static constexpr unsigned first=32, count=144;
    uint16_t ramp[14][16][count]{};
#elif defined(SHOP_LONGPLAY)
    uint16_t base[14][16]{};
#else
    uint16_t ramp[14][16][16]{};
#endif
    static constexpr unsigned rgb(unsigned r,unsigned g,unsigned b) {
        return r|(g<<5)|(b<<10);
    }
    constexpr ShopLamps() {
        constexpr unsigned cafe[]={
            0,rgb(2,2,2),rgb(5,4,3),rgb(8,6,5),rgb(11,9,6),rgb(14,11,8),
            rgb(18,15,10),rgb(21,17,12),rgb(25,21,16),rgb(30,27,21),
            rgb(5,10,10),rgb(11,19,18),rgb(23,29,25),
            rgb(12,5,2),rgb(22,11,5),rgb(31,24,12)};
        constexpr unsigned stalls[]={
            0,rgb(1,2,2),rgb(2,3,3),rgb(5,6,5),rgb(8,9,7),rgb(11,12,10),
            rgb(14,15,13),rgb(17,18,16),rgb(20,21,18),rgb(25,26,22),
            rgb(4,8,8),rgb(8,15,14),rgb(20,30,25),
            rgb(12,5,3),rgb(21,10,5),rgb(31,22,10)};
        constexpr unsigned ice[]={
            0,rgb(1,2,3),rgb(2,3,4),rgb(5,6,7),rgb(7,9,10),rgb(10,12,13),
            rgb(13,16,17),rgb(16,18,19),rgb(20,22,22),rgb(27,29,27),
            rgb(2,8,5),rgb(6,16,9),rgb(17,28,18),
            rgb(9,5,3),rgb(19,11,7),rgb(31,24,15)};
#ifndef SHOP_EXPOSURE
        for (int i=1;i<14;++i) {
            const auto lamp=[&](int j,int k) {
                const int a=i<6 ? generated::assets::roomPalette[j] : i<10 ? cafe[j] : stalls[j];
                const int b=i<6 ? cafe[j] : i<10 ? stalls[j] : ice[j];
                const int f=i<6 ? i-1 : i<10 ? i-5 : i-9;
                return (((a>>k&31)*(4-f)+(b>>k&31)*f)+2)>>2;
            };
            for (int j=0;j<47;++j) {
                // The first 47 entries retain normal-dependent lighting.
                const int step=j<25 ? 3 : 5;
                const int base=j<25 ? 1 : j<36 ? 10 : 13;
                const int pos=j<25 ? j : j<36 ? j-25 : j-36;
                const int start=base+pos/step;
                const int f=pos%step;
                for (int side=0;side<3;++side) {
                    unsigned ink=0;
                    for (int k=0;k<15;k+=5) {
                        const int v=(lamp(start,k)*(step-f)+(f ? lamp(start+1,k)*f : 0)+step/2)/step;
                        // Tint the steel while leaving emissive marks legible.
                        const int gain=j>=25 || !side ? 16 :
                            side==1 ? (k==0 ? 14 : k==5 ? 16 : 19) : (k==0 ? 20 : k==5 ? 16 : 14);
                        const int value=(v*gain+8)>>4;
                        ink|=(value<31 ? value : 31)<<k;
                    }
                    for (int w=0;w<16;++w) ramp[i][w][side*48+j]=washed(ink,w);
                }
            }
            // The rental glass shares three otherwise unused OBJ slots.
            // OBJ 127 is independent of the animated BG entry at 127.
            for (int w=0;w<16;++w) {
                ramp[i][w][47]=washed(rgb(10,3,7),w);
                ramp[i][w][95]=washed(rgb(21,6,12),w);
                ramp[i][w][143]=washed(rgb(30,15,20),w);
            }
#else
        for (int i=1;i<14;++i) for(int j=0;j<16;++j) {
            const int a=i<6 ? generated::assets::roomPalette[j] : i<10 ? cafe[j] : stalls[j];
            const int b=i<6 ? cafe[j] : i<10 ? stalls[j] : ice[j];
            const int f=i<6 ? i-1 : i<10 ? i-5 : i-9;
            int ink=0;
            for(int k=0;k<15;k+=5)
                ink|=((((a>>k&31)*(4-f)+(b>>k&31)*f)+2)>>2)<<k;
#ifdef SHOP_LONGPLAY
            base[i][j]=ink;
#else
            for (int w=0;w<16;++w) ramp[i][w][j]=washed(ink,w);
#endif
#endif
        }
    }
};
inline constexpr ShopLamps shopLamps{};
#endif
