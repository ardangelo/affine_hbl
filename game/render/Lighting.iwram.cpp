#include "Frame.hpp"
#include "Lighting.hpp"
#include "game/level/Level.hpp"
#include "register.hpp"
#include "system/Optimize.hpp"

namespace {
inline uint32_t lightKey(const LightingLine& line) {
    // LightingLine is exactly one aligned word with no padding.
    return __builtin_bit_cast(uint32_t, line);
}

// Each bank starts at the near light of its own room. Only the remaining
// distance attenuation needs the shared hardware darkening coefficient.
struct Falloff {
    uint8_t values[profile::rooms][2][32]{};
    constexpr Falloff() {
        for (unsigned room = 0; room < profile::rooms; ++room)
            for (unsigned group = 0; group < 2; ++group) {
                const auto peak =
                    lighting::level(level::sectors[room].lightLevel, 0, !group);
                for (unsigned level = 0; level < peak; ++level)
                    values[room][group][level] = ((peak - level) * 16 + peak / 2) / peak;
            }
    }
    constexpr unsigned operator()(LayerLighting row) const {
        return row.group < 2 ? values[row.room][row.group][row.lightLevel] : 0;
    }
};
constexpr Falloff falloff;
} // namespace
#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
__attribute__((section(".iwram8"),noinline))
#else
__attribute__((noinline))
#endif
GBA_OPTIMIZE("Os", "no-tree-loop-distribute-patterns") void buildLightingOutputImpl(
    const LightingFrame& lighting, const LightingFrame* previousLighting, PaletteFrame& palette) {
    // A rear lintel still uses the near palette with row attenuation.
    // A foreground gate replaces its own bank for this frame only.
    for (unsigned i = 0; i < profile::dynamicBanks; ++i)
        palette.gateLevels[i] = profile::paletteLevels[profile::gateBase + i];
    for (unsigned row = 0; row < 161; ++row) {
        const auto& line = lighting.rows[row];
        const uint32_t key = lightKey(line);
        // Exit gates are the only front ambient faces in block zero.
        // A gate has one shade for the frame, leaving BLDY to BG3.
        // Include clean rows since a gate can move without changing shade.
        const bool gate = line.front.group == uint8_t(bsp::LightingGroup::Ambient) &&
                          line.front.bank == 0 && profile::gateSlot(line.front.room) < profile::dynamicBanks;
        if (gate) palette.gateLevels[profile::gateSlot(line.front.room)] = line.front.lightLevel;
        if (previousLighting && key == lightKey(previousLighting->rows[row])) continue;
        // Resolve a run of identical dirty rows once. Stop at clean
        // rows so a moving boundary never rewrites an entire flat wall.
        const unsigned start = row;
        while (row < 160 && key == lightKey(lighting.rows[row + 1]) &&
               (!previousLighting || key != lightKey(previousLighting->rows[row + 1])))
            ++row;
        const auto a = line.front, b = line.back;
        constexpr auto base = tonc::BG_AFF_64x64 | tonc::BG_8BPP | tonc::BG_SBB30;
        const unsigned mosaic = b.lightLevel & FrontMosaic ? tonc::BgMosaic::mask : 0;
        const BackgroundControls control{uint16_t(base | (a.bank << 2) | mosaic | 1),
                                         uint16_t(base | (b.bank << 2) | 2)};
        const unsigned front = gate ? 0 : falloff(a), back = falloff(b);
        const unsigned amount = front > back ? front : back;
        const unsigned targets = (2 * front > amount ? 4 : 0) | (2 * back > amount ? 8 : 0);
        // Semi-transparent OBJ overrides brightness on the receiving
        // pixel. Fold the row's falloff into its background coefficient.
        const unsigned shadow = (profile::shadowWeight * (16 - amount) + 8) >> 4;
        // The beam and black floor shadows share the OBJ blend registers.
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
        constexpr unsigned foreground=10;
#else
        constexpr unsigned foreground=0;
#endif
        const EffectLine effect{uint16_t(0xc00 | (amount ? 0xc0 | targets : 0)),
                                uint16_t((shadow << 8) | foreground), uint16_t(amount)};
        for (unsigned i = start; i <= row; ++i) {
            palette.controls[i] = control;
            palette.effects.rows[i] = effect;
        }
    }
}

void buildLightingOutput(const LightingFrame& lighting, PaletteFrame& palette) {
    buildLightingOutputImpl(lighting, nullptr, palette);
}

void updateLightingOutput(const LightingFrame& lighting, const LightingFrame& previousLighting,
                          PaletteFrame& palette) {
    buildLightingOutputImpl(lighting, &previousLighting, palette);
}

#if defined(SHOP_ELBOW) && defined(SHOP_GAME) && defined(SYS_GBA)
namespace {
struct FoldedEffects {
    EffectLine rows[32]{};
    constexpr FoldedEffects() {
        for (unsigned i=0;i<32;++i) {
            const unsigned amount=falloff({0,0,1,uint8_t(i)});
            const unsigned shadow=(profile::shadowWeight*(16-amount)+8)>>4;
            rows[i]={uint16_t(0xc00|(amount ? 0xc4 : 0)),uint16_t((shadow<<8)|10),uint16_t(amount)};
        }
    }
};
__attribute__((section(".iwram"))) constexpr FoldedEffects foldedEffects{};
}

// Both visible landings share the hardware darkening coefficient.
// Match the regular path exactly, using the precomputed shadow table.
GBA_OPTIMIZE("O2") void foldedLighting(const LightingFrame& lighting,PaletteFrame& palette) {
    constexpr unsigned base=tonc::BG_AFF_64x64|tonc::BG_8BPP|tonc::BG_SBB30;
    for (unsigned y=0;y<160;++y) {
        // Read the packed line once, including the spare mosaic bit.
        // Most rows have no second plane. Extract the foreground level
        // directly from this word rather than fetching both bytes again.
        const uint32_t key=lightKey(lighting.rows[y]);
        const unsigned mosaic=(key>>25)&tonc::BgMosaic::mask;
        palette.controls[y]={uint16_t(base|(key&12)|mosaic|1),
                             uint16_t(base|((key>>16)&12)|2)};
        auto& dst=palette.effects.rows[y];
        if (((key>>16)&3)==InvalidLightingGroup) {
            const auto& fx=foldedEffects.rows[(key>>8)&31];
            dst.blendControl=fx.blendControl;
            dst.blendAlpha=fx.blendAlpha;
            dst.blendY=fx.blendY;
            continue;
        }
        const auto line=__builtin_bit_cast(LightingLine,key);
        const auto& a=foldedEffects.rows[line.front.group==InvalidLightingGroup ? 31 : line.front.lightLevel];
        const auto& b=foldedEffects.rows[line.back.lightLevel];
        const auto& darkest=a.blendY>b.blendY ? a : b;
        const unsigned amount=darkest.blendY;
        const unsigned targets=(2*a.blendY>amount ? 4 : 0)|(2*b.blendY>amount ? 8 : 0);
        dst={uint16_t(0xc00|(amount ? 0xc0|targets : 0)),darkest.blendAlpha,uint16_t(amount)};
    }
    palette.controls[160]={uint16_t(base|1),uint16_t(base|2)};
    palette.effects.rows[160]={0xc00, uint16_t((profile::shadowWeight<<8)|10), 0};
    for (unsigned i=0;i<profile::dynamicBanks;++i)
        palette.gateLevels[i]=profile::paletteLevels[profile::gateBase+i];
}
#endif
