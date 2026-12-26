#pragma once

#include <cstdint>
#include <type_traits>

#include "math/Fp.hpp"

namespace reg {
struct read_only {};
struct write_only {};
struct read_write {};
struct write_one_to_clear {};

template<class Spec, uint32_t Mask>
class Value {
    using Storage = typename Spec::storage_type;
    Storage raw_{};
    explicit constexpr Value(Storage raw) : raw_(raw) {}
    template<class, unsigned, unsigned, class> friend struct Field;
    template<class S, uint32_t A, uint32_t B>
    friend constexpr Value<S, A | B> operator|(Value<S, A>, Value<S, B>);
public:
    static constexpr uint32_t mask = Mask;
    constexpr Storage raw() const { return raw_; }
};

template<class S, uint32_t A, uint32_t B>
constexpr Value<S, A | B> operator|(Value<S, A> lhs, Value<S, B> rhs) {
    static_assert((A & B) == 0, "register field masks overlap");
    return Value<S, A | B>(typename S::storage_type(lhs.raw() | rhs.raw()));
}

template<class Spec, unsigned Shift, unsigned Width, class FieldValue = uint32_t>
struct Field {
    using Storage = typename Spec::storage_type;
    static_assert(Width > 0 && Width <= sizeof(Storage) * 8, "invalid field width");
    static_assert(Shift + Width <= sizeof(Storage) * 8, "field exceeds register");
    static constexpr uint32_t unshiftedMask = Width == 32 ? 0xffffffffu : ((1u << Width) - 1u);
    static constexpr uint32_t mask = unshiftedMask << Shift;

    template<FieldValue Constant>
    static constexpr Value<Spec, mask> constant() {
        static_assert(uint32_t(Constant) <= unshiftedMask, "constant does not fit field");
        return Value<Spec, mask>(Storage(uint32_t(Constant) << Shift));
    }

    static constexpr fixed::Checked<Value<Spec, mask>> checked(FieldValue value) {
        const uint32_t raw = uint32_t(value);
        return {Value<Spec, mask>(Storage((raw & unshiftedMask) << Shift)), raw <= unshiftedMask};
    }
};

template<class Spec>
class Register {
public:
    using Storage = typename Spec::storage_type;
    using Policy = typename Spec::access;
private:
#ifdef SYS_GBA
    static volatile Storage* pointer() { return reinterpret_cast<volatile Storage*>(Spec::address); }
public:
    constexpr Register() = default;
#else
    uintptr_t address_;
    volatile Storage* pointer() const { return reinterpret_cast<volatile Storage*>(address_); }
public:
    constexpr Register() : address_(Spec::address) {}
    explicit Register(volatile Storage& storage) : address_(reinterpret_cast<uintptr_t>(&storage)) {}
#endif

    template<class P = Policy, std::enable_if_t<std::is_same<P, read_only>::value ||
        std::is_same<P, read_write>::value || std::is_same<P, write_one_to_clear>::value, int> = 0>
    Storage read() const { return *pointer(); }

    template<uint32_t Mask, class P = Policy,
        std::enable_if_t<std::is_same<P, write_only>::value || std::is_same<P, read_write>::value, int> = 0>
    void write(Value<Spec, Mask> value) const { *pointer() = value.raw(); }

    template<class P = Policy,
        std::enable_if_t<std::is_same<P, write_only>::value || std::is_same<P, read_write>::value, int> = 0>
    void writeRaw(Storage value) const { *pointer() = value; }

    template<uint32_t Mask, class P = Policy, std::enable_if_t<std::is_same<P, read_write>::value, int> = 0>
    void modify(Value<Spec, Mask> value) const {
        *pointer() = Storage((*pointer() & Storage(~Mask)) | value.raw());
    }

    template<class P = Policy, std::enable_if_t<std::is_same<P, write_one_to_clear>::value, int> = 0>
    void ack(Storage mask) const { *pointer() = mask; }
};

} // namespace reg

namespace tonc {
template<uintptr_t Address, class Access = reg::read_write, class Storage = uint16_t>
struct RegisterSpec {
    using storage_type = Storage;
    using access = Access;
    static constexpr uintptr_t address = Address;
};

using DisplayControl = RegisterSpec<0x04000000>;
using DisplayStatus = RegisterSpec<0x04000004, reg::read_only>;
using Bg2Control = RegisterSpec<0x0400000c>;
using Bg3Control = RegisterSpec<0x0400000e>;
using Bg2Pa = RegisterSpec<0x04000020, reg::write_only>;
using Bg2Pb = RegisterSpec<0x04000022, reg::write_only>;
using Bg2Pc = RegisterSpec<0x04000024, reg::write_only>;
using Bg2Pd = RegisterSpec<0x04000026, reg::write_only>;
using Bg2X = RegisterSpec<0x04000028, reg::write_only, uint32_t>;
using Bg2Y = RegisterSpec<0x0400002c, reg::write_only, uint32_t>;
using Bg3Pa = RegisterSpec<0x04000030, reg::write_only>;
using Bg3Pb = RegisterSpec<0x04000032, reg::write_only>;
using Bg3Pc = RegisterSpec<0x04000034, reg::write_only>;
using Bg3Pd = RegisterSpec<0x04000036, reg::write_only>;
using Bg3X = RegisterSpec<0x04000038, reg::write_only, uint32_t>;
using Bg3Y = RegisterSpec<0x0400003c, reg::write_only, uint32_t>;
using Win0H = RegisterSpec<0x04000040, reg::write_only>;
using Win1H = RegisterSpec<0x04000042, reg::write_only>;
using Win0V = RegisterSpec<0x04000044, reg::write_only>;
using Win1V = RegisterSpec<0x04000046, reg::write_only>;
using WinIn = RegisterSpec<0x04000048>;
using WinOut = RegisterSpec<0x0400004a>;
using Mosaic = RegisterSpec<0x0400004c, reg::write_only>;
using BlendControl = RegisterSpec<0x04000050>;
using BlendAlpha = RegisterSpec<0x04000052, reg::write_only>;
using BlendY = RegisterSpec<0x04000054, reg::write_only>;
using BgPaletteEntry1 = RegisterSpec<0x05000002, reg::write_only>;
using KeyInput = RegisterSpec<0x04000130, reg::read_only>;
using Timer0Data = RegisterSpec<0x04000100>;
using Timer0Control = RegisterSpec<0x04000102>;
using Timer1Data = RegisterSpec<0x04000104>;
using Timer1Control = RegisterSpec<0x04000106>;
using Timer2Data = RegisterSpec<0x04000108>;
using Timer2Control = RegisterSpec<0x0400010a>;
using Timer3Data = RegisterSpec<0x0400010c>;
using Timer3Control = RegisterSpec<0x0400010e>;
using Dma0Source = RegisterSpec<0x040000b0, reg::write_only, uint32_t>;
using Dma0Destination = RegisterSpec<0x040000b4, reg::write_only, uint32_t>;
using Dma0Control = RegisterSpec<0x040000b8, reg::read_write, uint32_t>;
using Dma1Source = RegisterSpec<0x040000bc, reg::write_only, uint32_t>;
using Dma1Destination = RegisterSpec<0x040000c0, reg::write_only, uint32_t>;
using Dma1Control = RegisterSpec<0x040000c4, reg::read_write, uint32_t>;
using Dma2Source = RegisterSpec<0x040000c8, reg::write_only, uint32_t>;
using Dma2Destination = RegisterSpec<0x040000cc, reg::write_only, uint32_t>;
using Dma2Control = RegisterSpec<0x040000d0, reg::read_write, uint32_t>;
using Dma3Source = RegisterSpec<0x040000d4, reg::write_only, uint32_t>;
using Dma3Destination = RegisterSpec<0x040000d8, reg::write_only, uint32_t>;
using Dma3Control = RegisterSpec<0x040000dc, reg::read_write, uint32_t>;
using IrqEnable = RegisterSpec<0x04000200>;
using IrqFlags = RegisterSpec<0x04000202, reg::write_one_to_clear>;
using WaitControl = RegisterSpec<0x04000204>;
using IrqMaster = RegisterSpec<0x04000208>;
using VCount = RegisterSpec<0x04000006, reg::read_only>;

struct ObjAttr0 {
    using storage_type = uint16_t;
    using access = reg::read_write;
};
struct ObjAttr1 {
    using storage_type = uint16_t;
    using access = reg::read_write;
};
struct ObjAttr2 {
    using storage_type = uint16_t;
    using access = reg::read_write;
};
using ObjY = reg::Field<ObjAttr0, 0, 8>;
using ObjAffineMode = reg::Field<ObjAttr0, 8, 1>;
using ObjDoubleSize = reg::Field<ObjAttr0, 9, 1>;
using ObjMosaic = reg::Field<ObjAttr0, 12, 1>;
using ObjShape = reg::Field<ObjAttr0, 14, 2>;
using ObjX = reg::Field<ObjAttr1, 0, 9>;
using ObjAffineIndex = reg::Field<ObjAttr1, 9, 5>;
using ObjSize = reg::Field<ObjAttr1, 14, 2>;
using ObjTileIndex = reg::Field<ObjAttr2, 0, 10>;
using ObjPriority = reg::Field<ObjAttr2, 10, 2>;
using ObjPaletteBank = reg::Field<ObjAttr2, 12, 4>;
using DisplayMode = reg::Field<DisplayControl, 0, 3>;
using DisplayBg2 = reg::Field<DisplayControl, 10, 1>;
using DisplayBg3 = reg::Field<DisplayControl, 11, 1>;
using DisplayObj = reg::Field<DisplayControl, 12, 1>;
using DisplayWin0 = reg::Field<DisplayControl, 13, 1>;
using DisplayWin1 = reg::Field<DisplayControl, 14, 1>;
using BgPriority = reg::Field<Bg2Control, 0, 2>;
using BgCharBase = reg::Field<Bg2Control, 2, 2>;
using BgMosaic = reg::Field<Bg2Control, 6, 1>;
using Bg8bpp = reg::Field<Bg2Control, 7, 1>;
using BgScreenBase = reg::Field<Bg2Control, 8, 5>;
using BgWrap = reg::Field<Bg2Control, 13, 1>;
using BgAffineSize = reg::Field<Bg2Control, 14, 2>;
using WindowRight = reg::Field<Win0H, 0, 8>;
using WindowLeft = reg::Field<Win0H, 8, 8>;
using TimerPrescaler = reg::Field<Timer2Control, 0, 2>;
using TimerCascade = reg::Field<Timer2Control, 2, 1>;
using TimerIrq = reg::Field<Timer2Control, 6, 1>;
using TimerEnable = reg::Field<Timer2Control, 7, 1>;

inline constexpr uint16_t BG_AFF_64x64 = 2u << 14;
inline constexpr uint16_t BG_AFF_128x128 = 3u << 14;
inline constexpr uint16_t BG_CBB0 = 0u << 2;
inline constexpr uint16_t BG_SBB30 = 30u << 8;
inline constexpr uint16_t BG_SBB8 = 8u << 8;
inline constexpr uint16_t BG_8BPP = 1u << 7;
inline constexpr uint16_t DCNT_MODE2 = 2u;
inline constexpr uint16_t DCNT_BG2 = 1u << 10;
inline constexpr uint16_t DCNT_BG3 = 1u << 11;
inline constexpr uint16_t DCNT_OBJ = 1u << 12;
inline constexpr uint16_t DCNT_OBJ_1D = 1u << 6;
inline constexpr uint16_t DCNT_WIN0 = 1u << 13;
inline constexpr uint16_t DCNT_WIN1 = 1u << 14;
inline constexpr uint16_t IRQ_VBLANK = 1u;
inline constexpr uint32_t DMA_NOW_16 = 0x80000000u;
inline constexpr uint32_t DMA_NOW_32 = 0x84000000u;
inline constexpr uint32_t DMA_HBLANK_STREAM = 0xa2600000u;
inline constexpr uint16_t BLD_BG2_DARKEN = 3u << 6 | 1u << 2;
inline constexpr uint16_t BLD_BG3_DARKEN = 3u << 6 | 1u << 3;
inline constexpr uint16_t IRQ_HBLANK = 2u;
} // namespace tonc
