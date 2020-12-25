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
static inline constexpr auto screenHeight = 160;

static inline constexpr auto dispControl  = reg::read_write_overlay<vram::disp_control, 0x04000000>{};
static inline constexpr auto dispStat     = reg::read_write_overlay<vram::disp_status, 0x04000004>{};

static inline constexpr auto vcount = reg::read_only<uint16_t, 0x0400006>{};

static inline constexpr auto bg2Control = reg::read_write_overlay<vram::bg_control, uint16_t, 0x0400000c>{};

static inline constexpr auto bg2aff = vram::memmap<vram::affine::param, 0x04000020>{};
static inline constexpr auto bg2P   = vram::memmap<vram::affine::P,     0x04000020>{};
static inline constexpr auto bg2dx  = vram::memmap<vram::affine::dx,    0x04000028>{};

static inline constexpr auto win0Horz = reg::write_only_overlay<vram::win_horz, 0x4000040>{};
static inline constexpr auto win1Horz = reg::write_only_overlay<vram::win_horz, 0x4000042>{};
static inline constexpr auto win0Vert = reg::write_only_overlay<vram::win_vert, 0x4000044>{};
static inline constexpr auto win1Vert = reg::write_only_overlay<vram::win_vert, 0x4000046>{};
static inline constexpr auto winIn = reg::read_write_overlay<vram::win_in, 0x4000048>{};
static inline constexpr auto winOutObj = reg::read_write_overlay<vram::win_out_obj, 0x400004A>{};

static inline constexpr auto dma3Source  = reg::write_only<void const*, 0x040000D4>{};
static inline constexpr auto dma3Dest    = reg::write_only<void*, 0x040000D8>{};
static inline constexpr auto dma3Control = reg::write_only<uint32_t, 0x040000DC>{};

static inline constexpr auto biosIrqsRaised    = reg::read_write_overlay<vram::interrupt_mask, uint16_t, 0x03fffff8>{};
static inline constexpr auto irqServiceRoutine = reg::write_only<void(*)(void), 0x03fffffc>{};
static inline constexpr auto irqsEnabled       = reg::read_write_overlay<vram::interrupt_mask, uint16_t, 0x04000200>{};
static inline constexpr auto irqsRaised        = reg::read_write_overlay<vram::interrupt_mask, uint16_t, 0x04000202>{};
static inline constexpr auto irqsEnabledFlag   = reg::read_write_overlay<vram::interrupt_master, uint32_t, 0x04000208>{};

static inline constexpr auto palBank = vram::memmap<vram::pal_bank, 0x05000000>{};

static inline constexpr auto screenBlocks = vram::memmap<vram::screen_blocks, 0x06000000>{};
static inline constexpr auto charBlocks   = vram::memmap<vram::char_blocks,   0x06000000>{};

static inline void VBlankIntrWait()
{
	swi_call(0x05);
}

static inline constexpr void PumpEvents(event::queue_type& queue)
{
	queue.push_back(event::Key
		{ .type  = event::Key::Type::Right
		, .state = event::Key::State::On
	});
	queue.push_back(event::Key
		{ .type  = event::Key::Type::Down
		, .state = event::Key::State::On
	});
}

}; // struct GBA
