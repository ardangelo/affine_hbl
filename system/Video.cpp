#include "Video.hpp"
#include "game/render/Buffers.hpp"
#include <new>
#include "System.hpp"
#include "game/assets/TileStream.hpp"
#include "game/render/VistaPalette.hpp"
#include "game/World.hpp"

#ifdef SYS_GBA
namespace isr {
void install();
}
#endif

void video::initialize() {
#ifdef SYS_GBA
    sys.irqMaster.writeRaw(0);
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_BG2 | tonc::DCNT_BG3 | tonc::DCNT_WIN0 |
                             tonc::DCNT_WIN1);
    static_assert(generated::assets::affineMapSize == 64);
    constexpr auto mapSize = tonc::BG_AFF_64x64;
    sys.bg2Control.writeRaw(mapSize | tonc::BG_CBB0 | tonc::BG_SBB30 | tonc::BG_8BPP | 1u);
    sys.bg3Control.writeRaw(mapSize | tonc::BG_CBB0 | tonc::BG_SBB30 | tonc::BG_8BPP | 2u);
    sys.bg2Pb.writeRaw(0);
    sys.bg2Pc.writeRaw(0);
    sys.bg2Pd.writeRaw(0);
    sys.bg3Pb.writeRaw(0);
    sys.bg3Pc.writeRaw(0);
    sys.bg3Pd.writeRaw(0);
    sys.winOut.writeRaw(0x0010);
    sys.win0V.writeRaw(0x00a0);
    sys.win1V.writeRaw(0x00a0);
    sys.blendControl.writeRaw(0);
    sys.blendAlpha.writeRaw(0);
    sys.blendY.writeRaw(0);
#ifdef SHOP_GAME
    // 2x2 OBJ, 4x1 BG. The affine references change every HBlank, so
    // paired BG rows are authored explicitly. Each layer opts in.
    sys.mosaic.writeRaw(0x1103);
#endif
    for (uint16_t i = 0; i < 256; ++i)
        GBA::palette()[i] = backgroundColor(i);
    // Palette index zero still punches through each BG. This is the
    // backdrop seen only when no layer or OBJ covers a pixel.
    GBA::palette()[0] = WallShadowColor;
    unpackTiles(GBA::charBase0() + 0 * 8192, frames::storage.boot.packedBG0);
    unpackTiles(GBA::charBase0() + 1 * 8192, frames::storage.boot.packedBG1);
    unpackTiles(GBA::charBase0() + 2 * 8192, frames::storage.boot.packedBG2);
    unpackTiles(GBA::charBase0() + 3 * 8192, frames::storage.boot.packedBG3);
    unpackTiles(GBA::screenBase30(), frames::storage.boot.packedMap);
    unpackTiles(GBA::objVram(), frames::storage.boot.packedObj);
    // No IRQ can observe a partial page. Resetting the level later only
    // resets simulation and does not require the original tile streams.
    ::new (&frames::storage.live) frames::Pages{};
    for (uint16_t i = 0; i < 256; ++i)
        GBA::objPalette()[i] = generated::assets::objPalette[i];
    for (uint16_t entry = 0; entry < MaxObjEntries; ++entry) {
        GBA::oam()[entry * 4] = 0x0200;
        GBA::oam()[entry * 4 + 1] = 0;
        GBA::oam()[entry * 4 + 2] = 0;
        GBA::oam()[entry * 4 + 3] = 0;
    }
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_OBJ_1D | tonc::DCNT_BG2 |
                             tonc::DCNT_BG3 | tonc::DCNT_OBJ | tonc::DCNT_WIN0 | tonc::DCNT_WIN1);
    isr::install();
#endif
}
