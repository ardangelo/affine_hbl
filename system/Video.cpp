#include "Video.hpp"
#include "Optimize.hpp"
#include "game/render/Buffers.hpp"
#include <new>
#include "System.hpp"
#include "game/assets/TileStream.hpp"
#include "game/render/VistaPalette.hpp"
#include "game/render/ReflectedLight.hpp"
#include "game/World.hpp"

#ifdef SYS_GBA
namespace isr {
void install();
}
#endif

#ifdef SHOP_LONGPLAY
EWRAM_BSS bool frames::discardedFragments;
#endif
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace {
// Gameplay uses BG banks 2..11 and OBJ banks 10..15. Dynamic gate and
// cycle colors are resolved separately on publication. Bake the sixteen
// ramps once so damage costs a pair of short DMAs, even on multiboot.
// Each palette page can house two ramps beyond its lighting history.
struct Colors { uint16_t bg[160],obj[96]; };
struct Pair { Colors data[2]; };
static_assert(648+sizeof(Pair)<=sizeof(PaletteFrame::reserved));
static_assert(648>=sizeof(LightingFrame)+alignof(LightingFrame)-1);
EWRAM_SCRATCH Colors extra[12];
EWRAM_BSS uint8_t published;
#ifdef SHOP_TEAM
EWRAM_BSS GuardStream residentGuards;

// Called once per new OAM page while DMA3 is idle in VBlank. Each source
// is immutable, so a pointer comparison suffices even after a skipped page.
void publishGuards(const GuardStream& guards) {
    for (unsigned i=0;i<GuardStream::slots;++i) {
        const auto* src=guards.source[i];
        if (!src || src==residentGuards.source[i]) continue;
        sys.dma3Control.writeRaw(0);
        sys.dma3Source.writeRaw(reinterpret_cast<uintptr_t>(src));
        sys.dma3Destination.writeRaw(reinterpret_cast<uintptr_t>(
            GBA::objVram()+i*GuardStream::halfwords));
        sys.dma3Control.writeRaw(tonc::DMA_NOW_16|GuardStream::halfwords);
        residentGuards.source[i]=src;
    }
}
#endif
#ifdef SHOP_LONGPLAY
extern "C" const uint16_t longplayScale[1537];
void primeProjection() {
    sys.dma3Control.writeRaw(0);
    sys.dma3Source.writeRaw(reinterpret_cast<uintptr_t>(longplayScale));
    sys.dma3Destination.writeRaw(reinterpret_cast<uintptr_t>(frames::scaleCache));
    sys.dma3Control.writeRaw(tonc::DMA_NOW_16|1537);
}
#endif
Colors& colors(unsigned i) {
    if (i>=4) return extra[i-4];
    auto* storage=frames::storage.live.palettes[i/2].reserved+648;
    return std::launder(reinterpret_cast<Pair*>(storage))->data[i%2];
}
void buildColors() {
    for (auto& p:frames::storage.live.palettes) new (p.reserved+648) Pair;
    for (unsigned i=0;i<=15;++i) {
        auto& ramp=colors(i);
        for (unsigned j=0;j<160;++j)
            ramp.bg[j]=washed(backgroundColor(32+j),i);
        for (unsigned j=0;j<96;++j)
            ramp.obj[j]=washed(generated::assets::roomPalette[j],i);
    }
}
}
#endif

void video::initialize() {
#ifdef SYS_GBA
    sys.irqMaster.writeRaw(0);
#ifdef SHOP_LONGPLAY
    // Start on BG2. Only a page with two landings needs BG3.
    constexpr unsigned back=0;
#else
    constexpr unsigned back=tonc::DCNT_BG3;
#endif
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_BG2 | back | tonc::DCNT_WIN0 |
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
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    buildColors();
#ifdef SHOP_TEAM
    for (unsigned i=0;i<GuardStream::slots;++i)
        residentGuards.source[i]=generated::assets::objTiles+i*GuardStream::halfwords;
#endif
#ifdef SHOP_LONGPLAY
    primeProjection();
#endif
#endif
    for (uint16_t i = 0; i < 256; ++i)
        GBA::objPalette()[i] = generated::assets::objPalette[i];
    for (uint16_t entry = 0; entry < MaxObjEntries; ++entry) {
        GBA::oam()[entry * 4] = 0x0200;
        GBA::oam()[entry * 4 + 1] = 0;
        GBA::oam()[entry * 4 + 2] = 0;
        GBA::oam()[entry * 4 + 3] = 0;
    }
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_OBJ_1D | tonc::DCNT_BG2 |
                             back | tonc::DCNT_OBJ | tonc::DCNT_WIN0 | tonc::DCNT_WIN1);
    isr::install();
#endif
}

#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_ELBOW)
void video::publishColors(const ObjFrame& o) {
#ifdef SHOP_TEAM
    publishGuards(o.portal.guards);
#endif
#ifdef SHOP_LONGPLAY
    // The previous fragment upload has completed. Do this once per page,
    // never during a repeated VBlank while the next page is being built.
    if (o.fragmentWords>frames::scaleStart || frames::discardedFragments)
        primeProjection();
    frames::discardedFragments=false;
#endif
    const unsigned key=o.wash+16*o.roomLighting;
    if (key!=published) {
        const auto upload=[](const uint16_t* from,volatile uint16_t* to,unsigned n) {
            sys.dma3Control.writeRaw(0);
            sys.dma3Source.writeRaw(reinterpret_cast<uintptr_t>(from));
            sys.dma3Destination.writeRaw(reinterpret_cast<uintptr_t>(to));
            sys.dma3Control.writeRaw(tonc::DMA_NOW_16|n);
        };
        const auto& ramp=colors(o.wash);
        upload(ramp.bg,GBA::palette()+32,160);
        upload(o.roomLighting ? ramp.obj : generated::assets::objPalette+160,GBA::objPalette()+160,96);
#ifndef SHOP_EXPOSURE
        upload(o.roomLighting ? shopLamps.ramp[o.roomLighting][o.wash] :
               generated::assets::objPalette+ShopLamps::first,
               GBA::objPalette()+ShopLamps::first,ShopLamps::count);
#elif defined(SHOP_LONGPLAY)
        if (o.roomLighting>1) {
            for (unsigned i=0;i<16;++i)
                GBA::objPalette()[160+i]=washed(shopLamps.base[o.roomLighting][i],o.wash);
        }
#else
        if (o.roomLighting>1) upload(shopLamps.ramp[o.roomLighting][o.wash],GBA::objPalette()+160,16);
#endif
        if (o.roomLighting>=5) {
            for (int b=0;b<5;++b) for (int k=0;k<4;++k) {
                const auto color=reflected::accents.colors[o.roomLighting-5][b][k];
                GBA::objPalette()[(b+11)*16+reflected::inks[k]]=washed(color,o.wash);
            }
        }
        published=key;
    }
#ifndef SHOP_LONGPLAY
    const auto& shades=frames::storage.live.palettes[frames::paletteDisplayIndex];
    for (unsigned i=0;i<profile::dynamicBanks;++i) {
        auto* dst=GBA::palette()+(profile::gateBase+i)*16;
        const auto* src=gateShades.colors[shades.gateLevels[i]];
        for (unsigned j=0;j<16;++j) dst[j]=washed(src[j],o.wash);
    }
#else
    // Only inspection gives a dynamic color to the gate bank. Folded
    // terrain has horizontal lighting and leaves this bank at boot black.
    static_assert(profile::dynamicBanks==1 && profile::paletteLevels[profile::gateBase]==0);
#endif
    if constexpr (generated::assets::cycleIndex)
        GBA::palette()[generated::assets::cycleIndex]=washed(generated::assets::cycleColors[o.cycleTick],o.wash);
}
#endif
