#include <cstring>

#include <limits>

#include "System/system.hpp"
#include "triglut/Triglut.hpp"

#include "World.hpp"

#include "resources.hpp"

auto tanMulLut = TanMulLut{};
auto cosMulLut = CosMulLut{};
auto atanLut = AtanLut{};
auto invCosLut = InvCosLut{};

World::Camera::Camera()
	: D{}
	, x{coord_fp::max}
	, y{coord_fp::max}
	, z{coord_fp::max}
	, theta{}
	, fovTop{}
	, fovBottom{}
{}

void World::Camera::setFov(D_fp D_)
{
	// Calculate FOV from D and H
	D = D_;
	fovTop = float_atan2((H / 2), D.shift_to<8>());
	fovBottom = float_atan2(-(H / 2), D.shift_to<8>());
}

Angle World::Camera::clipFov(Angle a) const
{
	return (a > pi) ? std::max(a, fovBottom) : std::min(a, fovTop);
}

World::World()
	: m_cosValues{cosMulLut.begin()}
	, m_tanValues{tanMulLut.begin()}
	, m_atanValues{atanLut.begin()}
	, m_invCosValues{invCosLut.begin()}

	, m_mode{Mode::InGame}
	, m_incompleteCmd{}
	, m_camera{}
{
	// Store generated lookup tables

	// Set up background 2 for map
	auto constexpr charBlockBase = 0;
	auto constexpr screenBlockBase = 8;
	sys.bg2Control = vram::bg_control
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
		sys.palBank[i + 1] = res::diminished_palette[i];
	}

	// Set up charblocks for map
	memcpy((void*)&sys.charBlocks[0], (void const*)res::tiles.begin(),
		res::tiles.size() * sizeof(res::tiles[0]));

	// Write directly to screenblock to draw map
	for (uint8_t quadrant = 0; quadrant < 4; quadrant++) {
		for (uint32_t screenEntryIdx = 0; screenEntryIdx < 0x100; screenEntryIdx++) {
			sys.screenBlocks[screenBlockBase][(quadrant * 0x100) + screenEntryIdx] =
				vram::screen_entry{quadrant, quadrant, quadrant, quadrant};
		}
	}
	sys.screenBlocks[screenBlockBase][0] =
		vram::screen_entry{4, 0, 0, 0};

	for (int row = 0; row < 20; row++) {
		sys.screenBlocks[screenBlockBase][row * 16 +  0]
			= vram::screen_entry{3, 0, 0, 0};
		sys.screenBlocks[screenBlockBase][row * 16 +  7]
			= vram::screen_entry{0, 3, 0, 0};
	}
	for (int col = 0; col < 10; col++) {
		sys.screenBlocks[screenBlockBase][ 0 * 16 + col]
			= vram::screen_entry{3, 3, 3, 3};
		sys.screenBlocks[screenBlockBase][19 * 16 + col]
			= vram::screen_entry{3, 3, 3, 3};
	}

	// Set up camera for map
	m_camera.x = 0;
	m_camera.y = 0;
	m_camera.z = 0;
	m_camera.theta = Angle::from_uint16_t(0x750);
	m_camera.setFov(120);
}