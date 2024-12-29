#pragma once

// #include <tonc.h>

#include "register.hpp"
#include "vram.hpp"
#include "event.hpp"

#ifndef swi_call
#ifdef __thumb__
#define swi_call(x)   asm volatile("swi\t"#x ::: "r0", "r1", "r2", "r3")
#else
#define swi_call(x)   asm volatile("swi\t"#x"<<16" ::: "r0", "r1", "r2", "r3")
#endif
#endif

struct GBA
{
static inline constexpr auto screenWidth  = 240;
static inline constexpr auto screenHeight = 160;

static inline constexpr auto dispControl = reg::read_write<vram::disp_control, uint16_t, 0x04000000>{};
static inline constexpr auto dispStat = reg::read_write<vram::disp_status, uint16_t, 0x04000004>{};

static inline constexpr auto vcount
	= reg::read_only<uint16_t, uint16_t, 0x04000006>{};

static inline constexpr auto bg2Control
	= reg::read_write<vram::bg_control, uint16_t, 0x0400000c>{};

static inline constexpr auto bg2Pa
	= reg::write_only<vram::affine::P_elem, int16_t, 0x04000020>{};
static inline constexpr auto bg2Pb
	= reg::write_only<vram::affine::P_elem, int16_t, 0x04000022>{};
static inline constexpr auto bg2Pc
	= reg::write_only<vram::affine::P_elem, int16_t, 0x04000024>{};
static inline constexpr auto bg2Pd
	= reg::write_only<vram::affine::P_elem, int16_t, 0x04000026>{};
static inline constexpr auto bg2dxx
	= reg::write_only<vram::affine::dx_elem, int32_t, 0x04000028>{};
static inline constexpr auto bg2dxy
	= reg::write_only<vram::affine::dx_elem, int32_t, 0x0400002c>{};

static inline constexpr auto win0Horz
	= reg::write_only<vram::win_horz, uint16_t, 0x4000040>{};
static inline constexpr auto win1Horz
	= reg::write_only<vram::win_horz, uint16_t, 0x4000042>{};
static inline constexpr auto win0Vert
	= reg::write_only<vram::win_vert, uint16_t, 0x4000044>{};
static inline constexpr auto win1Vert
	= reg::write_only<vram::win_vert, uint16_t, 0x4000046>{};
static inline constexpr auto winIn
	= reg::read_write<vram::win_in, uint16_t, 0x4000048>{};
static inline constexpr auto winOutObj
	= reg::read_write<vram::win_out_obj, uint16_t, 0x400004A>{};

static inline constexpr auto blendControl
	= reg::write_only<vram::blend_control, uint16_t, 0x4000050>{};
static inline constexpr auto blendAlpha
	= reg::write_only<vram::blend_alpha, uint16_t, 0x4000052>{};
static inline constexpr auto blendFade
	= reg::write_only<uint16_t, uint16_t, 0x4000054>{};

static inline constexpr auto dma3Source
	= reg::write_only<void const*, uint32_t, 0x040000D4>{};
static inline constexpr auto dma3Dest
	= reg::write_only<void*, uint32_t, 0x040000D8>{};
static inline constexpr auto dma3Control
	= reg::write_only<uint32_t, uint32_t, 0x040000DC>{};

static inline constexpr auto timer0Data
	= reg::read_write<uint16_t, uint16_t, 0x4000100>{};
static inline constexpr auto timer0Control
	= reg::read_write<vram::timer_control, uint16_t, 0x4000102>{};
static inline constexpr auto timer1Data
	= reg::read_write<uint16_t, uint16_t, 0x4000104>{};
static inline constexpr auto timer1Control
	= reg::read_write<vram::timer_control, uint16_t, 0x4000106>{};
	static inline constexpr auto timer2Data
	= reg::read_write<uint16_t, uint16_t, 0x4000108>{};
static inline constexpr auto timer2Control
	= reg::read_write<vram::timer_control, uint16_t, 0x400010A>{};
	static inline constexpr auto timer3Data
	= reg::read_write<uint16_t, uint16_t, 0x400010C>{};
static inline constexpr auto timer3Control
	= reg::read_write<vram::timer_control, uint16_t, 0x400010E>{};

static inline constexpr auto keyinput
	 = reg::read_only<ioram::keyinput, uint16_t, 0x4000130>{};

static inline constexpr auto biosIrqsRaised
	= reg::read_write<vram::interrupt_mask, uint16_t, 0x03fffff8>{};
static inline constexpr auto irqServiceRoutine
	= reg::write_only<void(*)(void), uint32_t, 0x03fffffc>{};
static inline constexpr auto irqsEnabled
	= reg::read_write<vram::interrupt_mask, uint16_t, 0x04000200>{};
static inline constexpr auto irqsRaised
	= reg::read_write<vram::interrupt_mask, uint16_t, 0x04000202>{};
static inline constexpr auto irqsEnabledFlag
	= reg::read_write<vram::interrupt_master, uint32_t, 0x04000208>{};

static inline constexpr auto palBank = vram::memmap<vram::pal_bank, 0x05000000>{};

static inline constexpr auto screenBlocks
	= vram::memmap<vram::screen_blocks, 0x06000000>{};
static inline constexpr auto charBlocks
	= vram::memmap<vram::char_blocks,   0x06000000>{};

static inline void VBlankIntrWait()
{
	swi_call(0x05);
}

static inline void PumpEvents(event::Queue& queue)
{
	static constexpr auto cleared_keys = (uint16_t)0x3ff;
	static auto last_keyinput = cleared_keys;

	auto keyinput = cleared_keys & GBA::keyinput.Raw();

	if (keyinput == last_keyinput) {
		return;
	}

	auto changed = keyinput ^ last_keyinput;

	if (auto new_down = changed & (~keyinput)) {
		queue.push_back(event::InputEvent
			{ .action = event::InputAction::KeyDown
			, .data = (uint16_t)new_down
		});
	}

	if (auto new_up = changed & keyinput) {
		queue.push_back(event::InputEvent
			{ .action = event::InputAction::KeyUp
			, .data = (uint16_t)new_up
		});
	}

	last_keyinput = keyinput;
}

}; // struct GBA
static_assert(sizeof(GBA) == 1);
