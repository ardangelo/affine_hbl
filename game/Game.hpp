#pragma once

#include <array>

#include "vram.hpp"
#include "resources.hpp"
#include "math.hpp"

#include "system/System.hpp"
#include "World.hpp"
#include "Menu.hpp"

class Game
{
public: // types
	static constexpr auto BackupTics = 16;
	struct InputDelayBuffer : public circular_queue<World::Cmd, BackupTics>
	{
		uint32_t inputTime = 0;
		auto NextInputTimeFrame() {
			auto const lastInputTime = inputTime;
			inputTime = GetTime();
			return std::make_pair(lastInputTime, inputTime);
		}
	};

public: // members
	circular_queue<event::type, 16> m_eventQueue;
	InputDelayBuffer m_worldCmdQueue;
	World m_world;
	Menu m_menu;

	// Calculated during render and copied to IWRAM in FlipAffineBuffer
	struct RenderParams {
		vram::win_horz win0Horz;
		vram::affine::P_elem Pa;
		vram::affine::dx dx;
		uint16_t blendFade : 5;
		uint32_t _ : 27;
	} __attribute__((packed, aligned(4)));
	static_assert(sizeof(RenderParams) == 16);
	std::array<RenderParams, Sys::screenHeight> m_renderParams;

private: // helpers
	// 1. Try to collect input commands to simulate
	void tryFillCmds();
	// 2. Simulate world state from available input commands
	void drainCmds();

public: // interface
	static uint32_t GetTime();

	Game();

	// Collect and simulate input commands
	void Simulate();

	// Render game (menu, world) state into affine buffers
	IWRAM_CODE void Render();

	// Copy affine buffers to system video memory
	IWRAM_CODE void FlipAffineBuffer() const;
};
