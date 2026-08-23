#include <cassert>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "register.hpp"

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
}

int main() {
    static_assert(has_read<RO>::value && !has_write_raw<RO>::value);
    static_assert(!has_read<WO>::value && has_write_raw<WO>::value);
    static_assert(has_read<RW>::value && has_write_raw<RW>::value);
    static_assert(has_read<W1C>::value && !has_write_raw<W1C>::value && has_ack<W1C>::value);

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
