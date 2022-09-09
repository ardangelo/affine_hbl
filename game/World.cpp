#include <cstring>

#include "System/system.hpp"

#include "World.hpp"

#include "resources.hpp"

World::World()
	: m_mode{Mode::InGame}
	, m_incompleteCmd{}
	, m_camera{}
{
	// Set up background 2 for map
	auto constexpr charBlockBase = 0;
	auto constexpr screenBlockBase = 8;
	Sys::bg2Control = vram::bg_control
		{ .priority = 0
		, .charBlockBase = charBlockBase
		, .mosaicEnabled = false
		, .palMode = vram::bg_control::PalMode::Bits4
		, .screenBlockBase = screenBlockBase
		, .affineWrapEnabled = false
		, .mapSize = vram::bg_control::MapSize::Aff64x64
	};

	// Set up palette for map
	for (size_t i = 0; i < res::diminished_palette.size(); i++) {
		Sys::palBank[i + 1] = res::diminished_palette[i];
	}

	// Set up charblocks for map
	memcpy((void*)&Sys::charBlocks[0], (void const*)res::tiles.begin(),
		res::tiles.size() * sizeof(res::tiles[0]));

	// Write directly to screenblock to draw map
	for (uint8_t quadrant = 0; quadrant < 4; quadrant++) {
		for (uint32_t screenEntryIdx = 0; screenEntryIdx < 0x100; screenEntryIdx++) {
			Sys::screenBlocks[screenBlockBase][(quadrant * 0x100) + screenEntryIdx] =
				vram::screen_entry{quadrant, quadrant, quadrant, quadrant};
		}
	}
	Sys::screenBlocks[screenBlockBase][0] =
		vram::screen_entry{4, 0, 0, 0};

	for (int row = 0; row < 20; row++) {
		Sys::screenBlocks[screenBlockBase][row * 16 +  0]
			= vram::screen_entry{3, 0, 0, 0};
		Sys::screenBlocks[screenBlockBase][row * 16 +  7]
			= vram::screen_entry{0, 3, 0, 0};
	}
	for (int col = 0; col < 10; col++) {
		Sys::screenBlocks[screenBlockBase][ 0 * 16 + col]
			= vram::screen_entry{3, 3, 3, 3};
		Sys::screenBlocks[screenBlockBase][19 * 16 + col]
			= vram::screen_entry{3, 3, 3, 3};
	}
}