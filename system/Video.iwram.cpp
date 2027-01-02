#include "Video.hpp"
#include "System.hpp"
#ifdef SHOP_AUDIO
#include "Audio.hpp"
#endif
#include "game/render/Buffers.hpp"
#include "game/render/VistaPalette.hpp"
#include "game/level/Level.hpp"
#include "system/Optimize.hpp"
#ifdef SYS_GBA
#undef IWRAM_DATA
#undef EWRAM_DATA
#include <gba_interrupt.h>
#endif

#ifdef SYS_GBA
namespace {
volatile uint32_t refreshCount;
bool displayReady;
uint8_t programmedObjIndex = 0xff;
uint8_t previousCount;

IWRAM_CODE void programFrameStart(const RenderFrame& frame, const PaletteFrame& palette) {
    const auto& affine = frame.affine[0];
    sys.bg2Pa.writeRaw(uint16_t(affine.bg2Pa));
    sys.bg2Pb.writeRaw(uint16_t(affine.bg2Pb));
    sys.bg2Pc.writeRaw(uint16_t(affine.bg2Pc));
    sys.bg2Pd.writeRaw(uint16_t(affine.bg2Pd));
    sys.bg2X.writeRaw(uint32_t(affine.bg2X));
    sys.bg2Y.writeRaw(uint32_t(affine.bg2Y));
    sys.bg3Pa.writeRaw(uint16_t(affine.bg3Pa));
    sys.bg3Pb.writeRaw(uint16_t(affine.bg3Pb));
    sys.bg3Pc.writeRaw(uint16_t(affine.bg3Pc));
    sys.bg3Pd.writeRaw(uint16_t(affine.bg3Pd));
    sys.bg3X.writeRaw(uint32_t(affine.bg3X));
    sys.bg3Y.writeRaw(uint32_t(affine.bg3Y));
    const auto& window = frame.window[0];
    sys.win0H.writeRaw(window.win0H);
    sys.win1H.writeRaw(window.win1H);
    sys.win0V.writeRaw(window.win0V);
    sys.win1V.writeRaw(window.win1V);
    sys.winIn.writeRaw(window.winIn);
    sys.bg2Control.writeRaw(palette.controls[0].front);
    sys.bg3Control.writeRaw(palette.controls[0].back);
    const auto& effect = palette.effects.rows[0];
    sys.blendControl.writeRaw(effect.blendControl);
    sys.blendAlpha.writeRaw(effect.blendAlpha);
    sys.blendY.writeRaw(effect.blendY);
}

// DMA3 is idle between the last visible row and the next window stream.
// Keep this burst bounded to the live objects and completed tile streams.
IWRAM_CODE __attribute__((noinline)) void upload(volatile void* dst,const void* src,unsigned count) {
    if (!count) return;
    sys.dma3Control.writeRaw(0);
    sys.dma3Source.writeRaw(reinterpret_cast<uintptr_t>(src));
    sys.dma3Destination.writeRaw(reinterpret_cast<uintptr_t>(dst));
    sys.dma3Control.writeRaw(tonc::DMA_NOW_16 | count);
}

#if defined(SHOP_GAME) && defined(SHOP_PAVING)
// Map rows are 64 bytes apart. Halfword stores keep the neighbouring
// panorama intact. Only rebind changed windows on a successful page flip.
GBA_COLD_CODE GBA_OPTIMIZE("Os") void publishPaving(const ObjFrame& page) {
    using namespace generated::assets;
    static uint8_t floor=0xff, contact=0xff;
    auto copy=[](const uint16_t* src,int offset,int width,int rows) {
        auto* dst=GBA::screenBase30()+offset;
        for (int y=0;y<rows;++y,dst+=32)
            for (int x=0;x<width;++x) dst[x]=*src++;
    };
    if (floor!=page.paving.floorMap) {
        floor=page.paving.floorMap;
        copy(floorMaps+224*floor,8*32+18,14,16);
    }
    if (contact!=page.paving.contactMap) {
        contact=page.paving.contactMap;
        static_assert(sizeof(contactTiles)==34*512);
        auto* dst=GBA::charBase0()+8192+32*contactStart;
        upload(dst,contactTiles+256*contact,256);
        copy(contactMaps+56*contact,24*32+28,4,14);
    }
}
#endif

IWRAM_CODE GBA_OPTIMIZE("Os") void programDisplayedFrame() {
    if (!displayReady) return;
    const uint8_t displayIndex = frames::displayIndex;
    if (programmedObjIndex != displayIndex) {
        const auto& objects = frames::storage.live.objects[displayIndex];
#if defined(SHOP_GAME) && defined(SHOP_PAVING)
        publishPaving(objects);
#endif
        uploadOam(GBA::oam(), objects, previousCount, upload);
        auto* stream = GBA::objVram() + sizeof(generated::assets::objTiles)/2;
        upload(stream,objects.words,objects.wallWordCount*2);
        upload(stream+objects.wallWordCount*2,frames::storage.live.fragments,objects.fragmentWords*2);
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
        video::publishColors(objects);
#endif
        const auto& portal = objects.portal;
        upload(GBA::charBase0()+portal.firstTile*32,portal.words,portal.tileCount()*32);
#if !defined(SHOP_GAME) || !defined(SHOP_ELBOW)
        const auto& shades = frames::storage.live.palettes[frames::paletteDisplayIndex];
        for (unsigned i = 0; i < profile::dynamicBanks; ++i) {
            auto* dst = GBA::palette() + (profile::gateBase + i) * 16;
            const auto* src = gateShades.colors[shades.gateLevels[i]];
            for (unsigned j = 0; j < 16; ++j)
                dst[j] = src[j];
        }
        // Keep the animated color tied to the OBJ page even when lighting is reused.
        if constexpr (generated::assets::cycleIndex)
            GBA::palette()[generated::assets::cycleIndex] = generated::assets::cycleColors[objects.cycleTick];
#endif
        previousCount = objects.entryCount;
        programmedObjIndex = displayIndex;
    }
    sys.dma0Control.writeRaw(0);
    sys.dma3Control.writeRaw(0);
    sys.dma1Control.writeRaw(0);
    sys.dma2Control.writeRaw(0);
    const auto& display = frames::buffers[displayIndex];
    const uint8_t paletteIndex = frames::paletteDisplayIndex;
    const auto& palette = frames::storage.live.palettes[paletteIndex];
    const auto& effects = palette.effects;
    programFrameStart(display, palette);
    sys.dma0Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&display.affine[1])));
    sys.dma0Destination.writeRaw(uint32_t(tonc::Bg2Pa::address));
    sys.dma0Control.writeRaw(tonc::DMA_HBLANK_STREAM | 16u);
    sys.dma1Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&palette.controls[1])));
    sys.dma1Destination.writeRaw(uint32_t(tonc::Bg2Control::address));
    sys.dma1Control.writeRaw(tonc::DMA_HBLANK_STREAM | 2u);
    sys.dma2Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&effects.rows[1])));
    sys.dma2Destination.writeRaw(uint32_t(tonc::BlendControl::address));
    sys.dma2Control.writeRaw(tonc::DMA_HBLANK_STREAM | 3u);
#ifdef SHOP_LONGPLAY
    // Keep BG3 and window DMA idle on single-floor pages.
    const bool split=display.window[0].win0V;
    sys.dispControl.writeRaw(tonc::DCNT_MODE2 | tonc::DCNT_OBJ_1D | tonc::DCNT_BG2 |
        tonc::DCNT_OBJ | tonc::DCNT_WIN0 | tonc::DCNT_WIN1 | (split ? tonc::DCNT_BG3 : 0));
    if (!split) return;
#endif
    sys.dma3Source.writeRaw(uint32_t(reinterpret_cast<uintptr_t>(&display.window[1])));
    sys.dma3Destination.writeRaw(uint32_t(tonc::Win0H::address));
    sys.dma3Control.writeRaw(tonc::DMA_HBLANK_STREAM | 5u);
}

IWRAM_CODE void onVBlank() {
    ++refreshCount;
#ifdef SHOP_AUDIO
    pearl::tick();
#endif
    programDisplayedFrame();
}
} // namespace
#endif

namespace isr {
// Only registration runs from EWRAM. The VBlank handler stays in IWRAM.
GBA_COLD_CODE void install() {
#ifdef SYS_GBA
    irqInit();
#ifdef SHOP_AUDIO
    irqSet(IRQ_TIMER1, pearl::refill);
    irqEnable(IRQ_TIMER1);
#endif
    irqSet(IRQ_VBLANK, onVBlank);
    irqEnable(IRQ_VBLANK);
#endif
}
} // namespace isr

GBA_COLD_CODE uint32_t video::waitForPublication(unsigned period) {
#ifdef SYS_GBA
    static uint32_t previous;
    do {
        sys.VBlankIntrWait();
    } while (refreshCount - previous < period);
    const uint32_t now = refreshCount;
    const uint32_t elapsed = displayReady ? now - previous : period;
    previous = now;
    return elapsed;
#else
    for (unsigned i = 0; i < period; ++i)
        sys.VBlankIntrWait();
    return period;
#endif
}

IWRAM_CODE void video::publish() {
#ifdef SYS_GBA
    displayReady = true;
    programDisplayedFrame();
#else
    const uint8_t displayIndex = frames::displayIndex;
    sys.PublishFrame(
        frames::buffers[displayIndex], frames::storage.live.palettes[frames::paletteDisplayIndex],
        frames::storage.live.objects[displayIndex]);
#endif
}
