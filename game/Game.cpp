#include <cstring>

#include "Game.hpp"

// Global IRQ implementation
namespace irq
{

namespace iwram
{
	extern volatile uint32_t vblankCount;

	// Copied during IWRAM HBlank handler
	// Buffered by storage in Game object to prevent tearing
	extern std::array<vram::affine::P, Sys::screenHeight + 1> affineP;
	extern std::array<vram::affine::dx, Sys::screenHeight + 1> affinedx;
	extern std::array<vram::win_horz, Sys::screenHeight + 1> win0Horzs;

	IWRAM_CODE extern void isr();

	IWRAM_CODE extern void install();
} // namespace iwram

auto getVblankCount() { return iwram::vblankCount; }

} // namespace irq

template <typename T>
struct Responder
{
	T& target;
	Responder(T& target_) : target{target_} {}
	template <typename Arg>
	auto operator()(Arg&& var) const {
		return target.Respond(std::forward<Arg>(var));
	}
};

// struct Game

void Game::tryFillCmds()
{
	auto const [lastInputTime, inputTime] = m_worldCmdQueue.NextInputTimeFrame();

	for (auto tic = lastInputTime; tic < inputTime; tic++) {
		// Fill events
		Sys::PumpEvents(m_eventQueue);

		// Drain events
		while (!m_eventQueue.empty()) {
			auto const ev = m_eventQueue.pop_front();

			if (std::visit(Responder{m_menu}, ev)) {
				continue;
			}
			std::visit(Responder{m_world}, ev);
		}

		if (m_worldCmdQueue.full()) {
			break;
		} else {
			m_worldCmdQueue.push_back(m_world.BuildCmd());
		}
	}
}

void Game::drainCmds()
{
	while (!m_worldCmdQueue.empty()) {
		m_menu.Tick();

		auto const cmd = m_worldCmdQueue.pop_front();
		m_world.Tick(cmd);
	}
}

uint32_t Game::GetTime()
{
	return irq::getVblankCount() / 2;
}

Game::Game()
	: m_eventQueue{}
	, m_worldCmdQueue{}
	, m_world{}
	, m_menu{}
{
	Sys::dispControl = vram::disp_control
		{ .mode = vram::disp_control::VideoMode::Aff2
		, .bg2Enabled = 1
		, .win0Enabled = 1
	};

	Sys::dispStat = vram::disp_status
		{ .vblankIrqEnabled = 1
		, .hblankIrqEnabled = 1
	};

	auto constexpr charBlockBase = 0;
	auto constexpr screenBlockBase = 8;

	Sys::bg2Control = vram::bg_control
		{ .priority = 0
		, .charBlockBase = charBlockBase
		, .mosaicEnabled = false
		, .palMode = vram::bg_control::PalMode::Bits8
		, .screenBlockBase = screenBlockBase
		, .affineWrapEnabled = false
		, .mapSize = vram::bg_control::MapSize::Aff64x64
	};

	Sys::bg2Control |= vram::bg_control{ .affineWrapEnabled = false };

	Sys::winIn = vram::win_in { .win0_bg2 = 1 };
	Sys::winOutObj = vram::win_out_obj { .out_bg0 = 1 };
	Sys::win0Vert = vram::win_vert{ .bottom = Sys::screenHeight, .top = 0 };

	Sys::palBank[1] = res::Red;
	Sys::palBank[2] = res::Blue;
	Sys::palBank[3] = res::Green;
	Sys::palBank[4] = res::Grey;

	Sys::charBlocks[0][0] = res::tiles[0];
	Sys::charBlocks[0][1] = res::tiles[1];
	Sys::charBlocks[0][2] = res::tiles[2];
	Sys::charBlocks[0][3] = res::tiles[3];
	Sys::charBlocks[0][4] = res::tiles[4];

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

	Sys::bg2Pa = 512;
	Sys::bg2Pb = 0;
	Sys::bg2Pc = 0;
	Sys::bg2Pd = 512;
	Sys::bg2dxx = 0;
	Sys::bg2dxy = 0;
	Sys::win0Horz = { .right = Sys::screenWidth, .left = 0 };

	irq::iwram::install();
}

void Game::Simulate()
{
	tryFillCmds();
	drainCmds();
}

void Game::FlipAffineBuffer() const
{
	Sys::VBlankIntrWait();

	irq::iwram::affineP = m_affineP;
	irq::iwram::affinedx = m_affinedx;
	irq::iwram::win0Horzs = m_win0Horzs;

	irq::iwram::affineP[Sys::screenHeight] = m_affineP[0];
	irq::iwram::affinedx[Sys::screenHeight] = m_affinedx[0];
	irq::iwram::win0Horzs[Sys::screenHeight] = m_win0Horzs[0];
}
