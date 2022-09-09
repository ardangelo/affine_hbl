#pragma once

#include <array>

#include "vram.hpp"

#include "system/System.hpp"

#include "Projector.hpp"
#include "World.hpp"
#include "Menu.hpp"

// Global data and functions available to IRQ service routine
namespace isr
{
	// Copied during IWRAM HBlank handler
	// Buffered by storage in Game object to prevent tearing
	extern std::array<RenderParams, Sys::screenHeight> renderParams;

	IWRAM_CODE extern void isr();

	IWRAM_CODE extern void install();
} // namespace iwram

class TicTimer
{
private: // members
	// Previous tic count at the last time GetTime was called
	uint32_t m_last_tics;

	// Previous value of tic timer at the last time GetTime was called
	uint16_t m_last_timer_count;

public: // interface
	TicTimer()
		: m_last_tics{0}
		, m_last_timer_count{0}
	{
		Sys::timer3Data = 0x0;
		Sys::timer3Control = vram::timer_control
			{ .cascade = true
			, .enabled = true
		};

		// Count every 2 frames
		Sys::timer2Data = -550;
		Sys::timer2Control = vram::timer_control
			{ .freq = vram::timer_control::Freq::TenTwentyFour
			, .enabled = true
		};
	}

	uint32_t GetTime() {
		// Maximum of 0xffff backed-up tics between GetTime calls
		auto timer_count = Sys::timer3Data.Get();
		auto elapsed_tics = uint16_t(timer_count - m_last_timer_count);
		m_last_timer_count = timer_count;
		m_last_tics += elapsed_tics;
		return m_last_tics;
	}
};


class Game
{
public: // types

public: // members
	TicTimer m_ticTimer;
	uint32_t m_last_tic_simulated;

	// Calculated during render and copied to interrupt handler target
	// in FlipAffineBuffer
	RenderBuffer m_renderParams;

	Menu m_menu;
	World m_world;

private: // helpers
	// 1. Collect input events and distribute to Responders
	void pumpAndRespondEvents();

	// 2. Allow all Tickers to simulate state
	void runTickers();

public: // interface

	Game();

	// Get current game time
	uint32_t GetTime();

	// Collect and simulate input commands
	void Simulate();

	// Render game (menu, world) state into affine buffers
	IWRAM_CODE void Render();

	// Copy affine buffers to system video memory
	IWRAM_CODE void FlipAffineBuffer() const;
};
