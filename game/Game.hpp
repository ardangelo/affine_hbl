#pragma once

#include <array>

#include "vram.hpp"

#include "World.hpp"
#include "Menu.hpp"

// Global functions to support IRQ service routine
namespace isr
{
	IWRAM_CODE void isr();

	IWRAM_CODE void install();
} // namespace isr

class TicTimer
{
private: // members
	// Previous tic count at the last time GetTime was called
	uint32_t m_last_tics;

	// Previous value of tic timer at the last time GetTime was called
	uint16_t m_last_timer_count;

public: // interface
	TicTimer();

	uint32_t GetTime();
};

class Game
{
public: // types
	using RenderBuffer = std::array<RenderParams, Sys::screenHeight>;

public: // members
	TicTimer m_ticTimer;
	uint32_t m_last_tic_simulated;

	// Calculated during render and copied to interrupt handler target
	// in FlipAffineBuffer
	RenderBuffer m_renderParams;

	// If new render parameters are available for next Vblank
	bool m_newFrame;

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
	IWRAM_CODE void FlipAffineBuffer();
};
