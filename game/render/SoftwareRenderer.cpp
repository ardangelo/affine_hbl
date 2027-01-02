#include "SoftwareRenderer.hpp"
#include "register.hpp"
#ifdef SHOP_GAME
#include "system/Hud.hpp"
#endif
#include "VistaPalette.hpp"
#include "game/render/ReflectedLight.hpp"
#include "game/level/Level.hpp"

#include "Sprites.hpp"
#include "Renderer.hpp"
#include "game/generated/demo_assets.gen.hpp"

namespace {
uint8_t sampleBg(const AffineLayerLine& affine, int16_t pc, int32_t screenX, uint16_t control, const ObjFrame& objects) {
    const auto& portal=objects.portal;
    if (control & tonc::BgMosaic::mask) screenX &= ~3;
    const int32_t u = affine.X + int32_t(affine.PA) * screenX;
    const int32_t v = affine.Y + int32_t(pc) * screenX;
    const int32_t x = u >> 8;
    const int32_t y = v >> 8;
    constexpr int size = generated::assets::affineMapSize;
    if (x < 0 || x >= size * 8 || y < 0 || y >= size * 8) return 0;
    const unsigned block=(control>>2)&3;
    const unsigned col=x>>3, row=y>>3;
    unsigned id=generated::assets::tilemap[row*size+col];
#if defined(SHOP_GAME) && defined(SHOP_PAVING)
    if (block==1) {
        if (col>=36 && row-8<16) {
            const unsigned pos=objects.paving.floorMap*448+(row-8)*28+col-36;
            id=(generated::assets::floorMaps[pos/2]>>(8*(pos&1)))&255;
        } else if (col>=56 && row-24<14) {
            const unsigned pos=objects.paving.contactMap*112+(row-24)*8+col-56;
            id=(generated::assets::contactMaps[pos/2]>>(8*(pos&1)))&255;
        }
    }
#endif
    const unsigned tile=block*256+id;
    const unsigned pixel = (y & 7) * 8 + (x & 7);
#if defined(SHOP_GAME) && defined(SHOP_PAVING)
    if (block==1 && id-generated::assets::contactStart<8) {
        const unsigned offset=objects.paving.contactMap*512+(id-generated::assets::contactStart)*64+pixel;
        return uint8_t(generated::assets::contactTiles[offset/2]>>(8*(offset&1)));
    }
#endif
    if (tile * 64u < sizeof(generated::assets::tiles))
        return generated::assets::tiles[tile * 64 + pixel];
    const unsigned offset = unsigned(tile) - portal.firstTile;
    if (offset >= portal.tileCount()) return 0;
    return uint8_t(portal.words[offset * 16 + pixel / 4] >> (8 * (pixel & 3)));
}

uint32_t rgba(uint16_t color) {
    return 0xff000000u |
           (((color >> 10) & 31u) * 255u / 31u << 16) |
           (((color >> 5) & 31u) * 255u / 31u << 8) |
           ((color & 31u) * 255u / 31u);
}

bool dimensions(uint8_t shape, uint8_t size, int32_t& width, int32_t& height) {
    static constexpr uint8_t widths[3][4] = {
        {8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32},
    };
    static constexpr uint8_t heights[3][4] = {
        {8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64},
    };
    if (shape >= 3) return false;
    width = widths[shape][size];
    height = heights[shape][size];
    return true;
}

struct ObjSample {
    uint16_t color;
    uint8_t priority;
    bool present, shadow, beam=false;
};

ObjSample sampleObj(const ObjFrame& frame, int32_t screenX, int32_t screenY) {
    // Match the active attribute range published during VBlank. The
    // remaining entries only supply interleaved matrix components.
    for (uint16_t entryIndex = 0; entryIndex < frame.entryCount; ++entryIndex) {
        const OamEntry& entry = frame.oam[entryIndex];
        const bool affine = entry.attr0 & 0x100;
        if (!affine && (entry.attr0 & 0x200)) continue;

        int32_t sourceWidth = 0, sourceHeight = 0;
        if (!dimensions(uint8_t(entry.attr0 >> 14),
                        uint8_t(entry.attr1 >> 14),
                        sourceWidth, sourceHeight))
            continue;
        const bool doubleSize = (entry.attr0 & 0x0200u) != 0;
        const int32_t boundWidth = sourceWidth * (doubleSize ? 2 : 1);
        const int32_t boundHeight = sourceHeight * (doubleSize ? 2 : 1);
        int32_t left = entry.attr1 & 0x01ffu;
        if (left >= 256) left -= 512;
        int32_t top = entry.attr0 & 0x00ffu;
        if ((boundHeight < 128 && top >= 160) ||
            (boundHeight == 128 && top > 128))
            top -= 256;
        if (screenX < left || screenX >= left + boundWidth ||
            screenY < top || screenY >= top + boundHeight)
            continue;
        const uint8_t matrix = uint8_t((entry.attr1 >> 9) & 31u);
        const int16_t pa = affine ? frame.oam[matrix * 4 + 0].affine : 256;
        const int16_t pb = affine ? frame.oam[matrix * 4 + 1].affine : 0;
        const int16_t pc = affine ? frame.oam[matrix * 4 + 2].affine : 0;
        const int16_t pd = affine ? frame.oam[matrix * 4 + 3].affine : 256;
        const int mask = (entry.attr0 & tonc::ObjMosaic::mask) ? ~1 : ~0;
        const int32_t dx = (screenX & mask) - (left + boundWidth / 2);
        const int32_t dy = (screenY & mask) - (top + boundHeight / 2);
        const int32_t sourceXQ8 = int32_t(pa) * dx + int32_t(pb) * dy +
                                  sourceWidth * 128;
        const int32_t sourceYQ8 = int32_t(pc) * dx + int32_t(pd) * dy +
                                  sourceHeight * 128;
        int32_t sourceX = sourceXQ8 >> 8;
        int32_t sourceY = sourceYQ8 >> 8;
        if (sourceX < 0 || sourceX >= sourceWidth ||
            sourceY < 0 || sourceY >= sourceHeight)
            continue;
        if (!affine && (entry.attr1 & 0x1000)) sourceX = sourceWidth - 1 - sourceX;
        if (!affine && (entry.attr1 & 0x2000)) sourceY = sourceHeight - 1 - sourceY;
        if (entry.attr0 & 0x2000u) {
#if defined(SHOP_GAME) && defined(SHOP_ELBOW) && !defined(SHOP_EXPOSURE)
            const unsigned tile=(entry.attr2&1022u)+2*((sourceY>>3)*(sourceWidth>>3)+(sourceX>>3));
            const unsigned offset=(tile-FirstStreamTile)*32+(sourceY&7)*8+(sourceX&7);
            if (offset>=4u*frame.wallWordCount) continue;
            const auto index=reinterpret_cast<const uint8_t*>(frame.words)[offset];
            if (index-ShopLamps::first>=ShopLamps::count) continue;
            return {shopLamps.ramp[frame.roomLighting][frame.wash][index-ShopLamps::first],
                    uint8_t((entry.attr2>>10)&3u),true,false};
#else
            continue;
#endif
        }
        const uint32_t tile = (entry.attr2 & 0x03ffu) +
            uint32_t(sourceY >> 3) * uint32_t(sourceWidth >> 3) +
            uint32_t(sourceX >> 3);
        const uint32_t wordIndex = tile * 16u +
            uint32_t(sourceY & 7) * 2u + uint32_t((sourceX & 7) >> 2);
        constexpr unsigned base = sizeof(generated::assets::objTiles) / 2;
#ifdef SHOP_GAME
        if (wordIndex >= base + 2u * (WallWordCapacity + FragmentWords)) {
            const auto color = hud::sample(wordIndex, (sourceX & 3) * 4);
            if (color) return {color, 0, true, false};
            continue;
        }
#endif
        if (wordIndex >= base + 2u * (frame.wallWordCount + frame.fragmentWords)) continue;
#ifdef SHOP_TEAM
        const unsigned guard=tile/GuardStream::tiles;
        const auto* pixels=guard<GuardStream::slots ? frame.portal.guards.source[guard] : nullptr;
#endif
        const uint16_t word =
#ifdef SHOP_TEAM
            pixels ? pixels[wordIndex%GuardStream::halfwords] :
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
            frame.portal.view == PortalFrame::Runner && tile - frame.portal.firstTile < 64 ?
            uint16_t(frame.portal.words[(wordIndex - frame.portal.firstTile*16) >> 1] >>
                     ((wordIndex & 1) * 16)) :
#endif
            wordIndex < base ? generated::assets::objTiles[wordIndex] :
            uint16_t(frame.words[(wordIndex - base) >> 1] >> ((wordIndex & 1) * 16));
        const uint8_t index = uint8_t(
            (word >> (uint32_t(sourceX & 3) * 4u)) & 15u);
        if (index == 0) continue;
        const uint8_t bank = uint8_t(entry.attr2 >> 12);
        auto color = generated::assets::objPalette[bank * 16u + index];
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
        // HUD bank zero retains full saturation during damage recovery.
        if (!bank && unsigned(index-hud::beamInk)<4 && (entry.attr0&0xc00)==0x400)
            return {hud::beamRamp[index-hud::beamInk],0,true,true,true};
#ifdef SHOP_EXPOSURE
        if (frame.roomLighting>1 && bank==10)
            return {shopLamps.ramp[frame.roomLighting][frame.wash][index],
                    uint8_t((entry.attr2 >> 10) & 3u),true,(entry.attr0 & 0xc00)==0x400};
#endif
        if (frame.roomLighting>1 && bank>=11)
            color=reflected::actor(frame.roomLighting,bank,index);
        else if (frame.roomLighting && bank >= 10)
            color = generated::assets::roomPalette[(bank - 10) * 16u + index];
#endif
#ifdef SHOP_GAME
        color=washed(color,frame.wash);
#endif
        return {color,
                uint8_t((entry.attr2 >> 10) & 3u), true, (entry.attr0 & 0xc00) == 0x400};
    }
    return {0, 0, false, false};
}
}

void renderSoftwareFrame(const RenderFrame& frame, const PaletteFrame& palette,
                         const ObjFrame& objects,
                         uint32_t (&pixels)[240 * 160]) {
    for (int32_t y = 0; y < 160; ++y) {
        const auto back = renderLayer(frame, uint16_t(y), 1);
        const auto front = renderLayer(frame, uint16_t(y), 0);
        const uint8_t flags = frame.flags[y];
        const auto& paletteLine = palette.controls[y];
        for (int32_t x = 0; x < 240; ++x) {
            uint8_t index = 0;
            uint8_t sampledLayer = 0xff;
            if ((flags & 1u) && x >= front.left && x < front.right) {
                index = sampleBg(front, frame.affine[y].bg2Pc, x, paletteLine.front, objects);
                if (index != 0) sampledLayer = 0;
            }
            if (index == 0 && (flags & 2u) &&
                x >= back.left && x < back.right) {
                index = sampleBg(back, frame.affine[y].bg3Pc, x, paletteLine.back, objects);
                if (index != 0) sampledLayer = 1;
            }
            const ObjSample object = sampleObj(objects, x, y);
            const uint8_t bgPriority = sampledLayer == 0 ? 1 :
                                       sampledLayer == 1 ? 2 : 0xff;
            if (object.present && !object.shadow &&
                (sampledLayer == 0xff || object.priority <= bgPriority)) {
                pixels[y * 240 + x] = rgba(object.color);
                continue;
            }
            uint16_t color = index ? backgroundColor(index) : WallShadowColor;
            if constexpr (generated::assets::cycleIndex)
                if (index == generated::assets::cycleIndex) color = generated::assets::cycleColors[objects.cycleTick];
            const unsigned gate = (index >> 4) - profile::gateBase;
            if (gate < profile::dynamicBanks) color = gateShades.colors[palette.gateLevels[gate]][index & 15];
#ifdef SHOP_GAME
            color=washed(color,objects.wash);
#endif
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
            // A translucent OBJ blends only with the selected BG2/BG3 pixel.
            if (object.beam) {
                if (sampledLayer>=2) color=object.color;
                else {
                    const auto weights=palette.effects.rows[y].blendAlpha;
                    auto mix=[&](int shift) {
                        const int c=(((color>>shift)&31)*(weights>>8)+
                                     ((object.color>>shift)&31)*(weights&31))>>4;
                        return (c<32 ? c : 31)<<shift;
                    };
                    color=mix(0)|mix(5)|mix(10);
                }
            } else
#endif
            if (object.shadow && sampledLayer < 2) {
                const unsigned evb = palette.effects.rows[y].blendAlpha >> 8;
                const unsigned rb = ((color & 0x7c1f) * evb >> 4) & 0x7c1f;
                color = rb | (((color & 0x3e0) * evb >> 4) & 0x3e0);
            } else if (sampledLayer < 2)
                color = applyLightingEffect(
                    color, sampledLayer, palette.effects.rows[y]);
            pixels[y * 240 + x] = rgba(color);
        }
    }
}
