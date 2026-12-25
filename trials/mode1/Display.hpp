#pragma once
#include "system/GBA.hpp"
#include "game/render/Buffers.hpp"
#include "game/render/Turn.hpp"

namespace mode1 {
constexpr int pageBytes = 30 * 20 * 32;
constexpr int mapBlock = 19;
static_assert(pageBytes * 2 <= mapBlock * 2048 && (mapBlock + 2) * 2048 <= 3 * 16384);
static_assert((2 * pageBytes - 16384) / 32 <= 1024);
constexpr uint16_t control(unsigned slot) {
    return 1 | (slot << 2) | ((mapBlock + slot) << 8);
}
inline auto pixels() {
    return GBA::charBase0() + frames::buildIndex * (pageBytes / 2);
}
constexpr bool planeTilesFit() {
    for (int i = 39 * 64; i < 4096; ++i)
        if (generated::assets::tilemap[i] >= 16) return false;
    return true;
}
static_assert(planeTilesFit());

// Called after the one-time panel extraction. The inspection atlas is
// disposable here. Keep both halves of the original 512x512 plane map.
inline void install() {
    GBA::dispControl.writeRaw(0x80);
#ifndef BASELINE
    // Both planes share the same lighting and bank after repacking.
    for (auto& frame : frames::lightingBuffers)
        for (auto& line : frame.rows)
            line={{0,3,1,31},{InvalidLightingGroup,0,0,0}};
#endif
    auto* base = GBA::charBase0();
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < 512; ++i)
            base[3*8192 + 512*side + i] = base[(1+side)*8192 + i];
        auto* map = base + (mapBlock+side)*1024;
        constexpr unsigned bank = turns::bank;
        static_assert(bank >= 8 && bank < 16);
        for (int y = 0; y < 20; ++y)
            for (int x = 0; x < 30; ++x)
                map[y*32+x] = (bank<<12) | (side*(pageBytes-16384)/32 + x*20+y);
    }
    for (int i = 0; i < 2048; ++i) {
        auto& pair = GBA::screenBase30()[i];
        pair = i < 39*32 ? 0 : pair + ((i & 16) ? 0x1010 : 0);
    }
    for (int i = 1; i < 16; ++i)
        GBA::palette()[16*turns::bank+i] = generated::assets::objPalette[16*turns::bank+i];
}
inline void present(unsigned slot) {
    reg::Register<tonc::RegisterSpec<0x04000008>> bg0;
    bg0.writeRaw(control(slot));
    GBA::dispControl.writeRaw(1 | (1<<8) | tonc::DCNT_OBJ_1D | tonc::DCNT_BG2 | tonc::DCNT_OBJ);
}
}
