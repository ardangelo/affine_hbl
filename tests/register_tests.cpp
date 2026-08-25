#include <cassert>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "register.hpp"
#include "game/World.hpp"

namespace {
template<class T, class = void> struct has_read : std::false_type {};
template<class T> struct has_read<T, std::void_t<decltype(std::declval<T>().read())>> : std::true_type {};
template<class T, class = void> struct has_write_raw : std::false_type {};
template<class T> struct has_write_raw<T, std::void_t<decltype(std::declval<T>().writeRaw(uint16_t{}))>> : std::true_type {};
template<class T, class = void> struct has_ack : std::false_type {};
template<class T> struct has_ack<T, std::void_t<decltype(std::declval<T>().ack(uint16_t{}))>> : std::true_type {};

using RO = reg::Register<tonc::KeyInput>;
using WO = reg::Register<tonc::Win0H>;
using RW = reg::Register<tonc::DisplayControl>;
using W1C = reg::Register<tonc::IrqFlags>;
using BlendAlphaWO = reg::Register<tonc::BlendAlpha>;
using Dma2RW = reg::Register<tonc::Dma2Control>;
}

int main() {
    static_assert(has_read<RO>::value && !has_write_raw<RO>::value);
    static_assert(!has_read<WO>::value && has_write_raw<WO>::value);
    static_assert(has_read<RW>::value && has_write_raw<RW>::value);
    static_assert(has_read<W1C>::value && !has_write_raw<W1C>::value && has_ack<W1C>::value);
    static_assert(!has_read<BlendAlphaWO>::value &&
                  has_write_raw<BlendAlphaWO>::value);
    static_assert(has_read<Dma2RW>::value && has_write_raw<Dma2RW>::value);

    constexpr auto mode = tonc::DisplayMode::constant<2>();
    constexpr auto bg2 = tonc::DisplayBg2::constant<1>();
    constexpr auto bg3 = tonc::DisplayBg3::constant<1>();
    constexpr auto win0 = tonc::DisplayWin0::constant<1>();
    constexpr auto win1 = tonc::DisplayWin1::constant<1>();
    constexpr auto display = mode | bg2 | bg3 | win0 | win1;
    static_assert(display.raw() == 0x6c02);
    static_assert((tonc::BG_AFF_128x128 | tonc::BG_SBB8 | tonc::BG_8BPP) == 0xc880);
    static_assert((tonc::BG_AFF_128x128 | tonc::BG_SBB8 | tonc::BG_8BPP | 1) == 0xc881);
    static_assert((uint16_t(12) << 8 | 230) == 0x0ce6);
    static_assert((3u | 0x80u) == 0x83u);
    static_assert((4u | 0x80u) == 0x84u);
    static_assert((tonc::IRQ_VBLANK | tonc::IRQ_HBLANK) == 3u);
    static_assert(tonc::Dma0Source::address == 0x040000b0);
    static_assert(tonc::DisplayStatus::address == 0x04000004);
    static_assert(tonc::Dma0Destination::address == 0x040000b4);
    static_assert(tonc::Dma0Control::address == 0x040000b8);
    static_assert(tonc::Dma1Source::address == 0x040000bc);
    static_assert(tonc::Dma1Destination::address == 0x040000c0);
    static_assert(tonc::Dma1Control::address == 0x040000c4);
    static_assert(tonc::Dma2Source::address == 0x040000c8);
    static_assert(tonc::Dma2Destination::address == 0x040000cc);
    static_assert(tonc::Dma2Control::address == 0x040000d0);
    static_assert(tonc::Dma3Source::address == 0x040000d4);
    static_assert(tonc::Dma3Destination::address == 0x040000d8);
    static_assert(tonc::Dma3Control::address == 0x040000dc);
    static_assert(tonc::Bg2Pa::address == 0x04000020);
    static_assert(tonc::Win0H::address == 0x04000040);
    static_assert(tonc::BlendControl::address == 0x04000050);
    static_assert(tonc::BlendAlpha::address == 0x04000052);
    static_assert(tonc::BlendY::address == 0x04000054);
    static_assert(tonc::BgPaletteEntry1::address == 0x05000002);
    static_assert((tonc::DMA_HBLANK_STREAM | 16u) == 0xa2600010u);
    static_assert((tonc::DMA_HBLANK_STREAM | 5u) == 0xa2600005u);
    static_assert((tonc::DMA_HBLANK_STREAM | 11u) == 0xa260000bu);
    static_assert((tonc::DMA_HBLANK_STREAM | 3u) == 0xa2600003u);
    static_assert(tonc::BLD_BG2_DARKEN == 0x00c4u);
    static_assert(tonc::BLD_BG3_DARKEN == 0x00c8u);
    static_assert(sizeof(EffectLine) == 6);
    static_assert(offsetof(EffectLine, blendControl) == 0);
    static_assert(offsetof(EffectLine, blendAlpha) == 2);
    static_assert(offsetof(EffectLine, blendY) == 4);

    auto bad = tonc::DisplayMode::checked(8);
    assert(!bad.ok && bad.value.raw() == 0);
    auto good = tonc::DisplayMode::checked(2);
    assert(good.ok && good.value.raw() == 2);

    volatile uint16_t backing = 3;
    reg::Register<tonc::IrqFlags> irq(backing);
    assert(irq.read() == 3);
    irq.ack(2);
    assert(backing == 2);

    volatile uint16_t displayBacking = 0;
    reg::Register<tonc::DisplayControl> displayRegister(displayBacking);
    displayRegister.write(display);
    assert(displayBacking == 0x6c02);
    displayRegister.modify(tonc::DisplayObj::constant<1>());
    assert(displayBacking == 0x7c02);
    return 0;
}
