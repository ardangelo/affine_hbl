#pragma once

#include <cstdint>

#include "event.hpp"
#include "register.hpp"

#ifndef swi_call
#ifdef __thumb__
#define swi_call(x) asm volatile("swi\t" #x ::: "r0", "r1", "r2", "r3")
#else
#define swi_call(x) asm volatile("swi\t" #x "<<16" ::: "r0", "r1", "r2", "r3")
#endif
#endif

struct GBA {
    static inline constexpr int screenWidth = 240;
    static inline constexpr int screenHeight = 160;

    static inline reg::Register<tonc::DisplayControl> dispControl;
    static inline reg::Register<tonc::DisplayStatus> dispStatus;
    static inline reg::Register<tonc::Bg2Control> bg2Control;
    static inline reg::Register<tonc::Bg3Control> bg3Control;
    static inline reg::Register<tonc::Bg2Pa> bg2Pa;
    static inline reg::Register<tonc::Bg2Pb> bg2Pb;
    static inline reg::Register<tonc::Bg2Pc> bg2Pc;
    static inline reg::Register<tonc::Bg2Pd> bg2Pd;
    static inline reg::Register<tonc::Bg2X> bg2X;
    static inline reg::Register<tonc::Bg2Y> bg2Y;
    static inline reg::Register<tonc::Bg3Pa> bg3Pa;
    static inline reg::Register<tonc::Bg3Pb> bg3Pb;
    static inline reg::Register<tonc::Bg3Pc> bg3Pc;
    static inline reg::Register<tonc::Bg3Pd> bg3Pd;
    static inline reg::Register<tonc::Bg3X> bg3X;
    static inline reg::Register<tonc::Bg3Y> bg3Y;
    static inline reg::Register<tonc::Win0H> win0H;
    static inline reg::Register<tonc::Win1H> win1H;
    static inline reg::Register<tonc::Win0V> win0V;
    static inline reg::Register<tonc::Win1V> win1V;
    static inline reg::Register<tonc::WinIn> winIn;
    static inline reg::Register<tonc::WinOut> winOut;
    static inline reg::Register<tonc::Mosaic> mosaic;
    static inline reg::Register<tonc::BlendControl> blendControl;
    static inline reg::Register<tonc::BlendAlpha> blendAlpha;
    static inline reg::Register<tonc::BlendY> blendY;
    static inline reg::Register<tonc::Dma0Source> dma0Source;
    static inline reg::Register<tonc::Dma0Destination> dma0Destination;
    static inline reg::Register<tonc::Dma0Control> dma0Control;
    static inline reg::Register<tonc::Dma1Source> dma1Source;
    static inline reg::Register<tonc::Dma1Destination> dma1Destination;
    static inline reg::Register<tonc::Dma1Control> dma1Control;
    static inline reg::Register<tonc::Dma2Source> dma2Source;
    static inline reg::Register<tonc::Dma2Destination> dma2Destination;
    static inline reg::Register<tonc::Dma2Control> dma2Control;
    static inline reg::Register<tonc::Dma3Source> dma3Source;
    static inline reg::Register<tonc::Dma3Destination> dma3Destination;
    static inline reg::Register<tonc::Dma3Control> dma3Control;
    static inline reg::Register<tonc::Timer0Data> timer0Data;
    static inline reg::Register<tonc::Timer0Control> timer0Control;
    static inline reg::Register<tonc::Timer1Data> timer1Data;
    static inline reg::Register<tonc::Timer1Control> timer1Control;
    static inline reg::Register<tonc::Timer2Data> timer2Data;
    static inline reg::Register<tonc::Timer2Control> timer2Control;
    static inline reg::Register<tonc::Timer3Data> timer3Data;
    static inline reg::Register<tonc::Timer3Control> timer3Control;
    static inline reg::Register<tonc::KeyInput> keyInput;
    static inline reg::Register<tonc::IrqEnable> irqEnable;
    static inline reg::Register<tonc::IrqFlags> irqFlags;
    static inline reg::Register<tonc::WaitControl> waitControl;
    static inline reg::Register<tonc::IrqMaster> irqMaster;
    static inline reg::Register<tonc::VCount> vcount;
    uint16_t previousKeys{};

    static volatile uint16_t& biosIrqFlags() { return *reinterpret_cast<volatile uint16_t*>(0x03fffff8); }
    static void (*volatile* irqVector())() { return reinterpret_cast<void (*volatile*)()>(0x03fffffc); }
    static volatile uint16_t* palette() { return reinterpret_cast<volatile uint16_t*>(0x05000000); }
    static volatile uint16_t* objPalette() { return reinterpret_cast<volatile uint16_t*>(0x05000200); }
    static volatile uint16_t* charBase0() { return reinterpret_cast<volatile uint16_t*>(0x06000000); }
    static volatile uint16_t* screenBase30() { return reinterpret_cast<volatile uint16_t*>(0x0600f000); }
    static volatile uint16_t* objVram() { return reinterpret_cast<volatile uint16_t*>(0x06010000); }
    static volatile uint16_t* oam() { return reinterpret_cast<volatile uint16_t*>(0x07000000); }

    static void VBlankIntrWait() { swi_call(0x05); }
    void PumpEvents(event::Queue& queue) {
        const uint16_t current = uint16_t(~keyInput.read()) & 0x03ffu;
        const uint16_t changed = uint16_t(current ^ previousKeys);
        for (uint8_t bit = 0; bit < uint8_t(event::Key::Count); ++bit) {
            if (!(changed & (1u << bit))) continue;
            queue.push({(current & (1u << bit)) ? event::EventType::KeyDown : event::EventType::KeyUp,
                        event::Key(bit)});
        }
        previousKeys = current;
    }
};

static_assert(sizeof(GBA) == sizeof(uint16_t), "only the key history needs storage");
