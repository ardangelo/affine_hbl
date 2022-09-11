#include "Game.hpp"

static constexpr auto hblankEnabledMask = vram::interrupt_mask
	{ .hblank = 1
};
static constexpr auto interruptsEnabled = vram::interrupt_master
	{ .enabled = 1
};

namespace isr
{

std::array<RenderParams, Sys::screenHeight> renderParams;

IWRAM_CODE
void isr()
{
	auto irqsHandled = sys.irqsRaised & sys.irqsEnabled;
	sys.biosIrqsRaised |= irqsHandled;

	if (irqsHandled.hblank) {
		auto vcount = sys.vcount.Get();
		if (vcount < Sys::screenHeight) {

			// Vcount contains the last scanline that was drawn
			// Set the parameters for the next scanline now
			auto h = (vcount == (Sys::screenHeight - 1)) ? 0 : (vcount + 1);

			sys.bg2Pa = renderParams[h].Pa;
			sys.bg2dxx = renderParams[h].dx[0];
			sys.bg2dxy = renderParams[h].dx[1];
			sys.win0Horz = renderParams[h].win0Horz;
			sys.blendFade = renderParams[h].blendFade;
		}
	}

	sys.irqsRaised = irqsHandled;
}

IWRAM_CODE
void install()
{
	sys.irqServiceRoutine = isr;
	sys.irqsEnabled = vram::interrupt_mask
		{ .vblank = 1
		, .hblank = 1
	};
	sys.irqsEnabledFlag = interruptsEnabled;
}

} // namespace irq

uint32_t TicTimer::GetTime()
{
	// Maximum of 0xffff backed-up tics between GetTime calls
	auto timer_count = sys.timer3Data.Get();
	auto elapsed_tics = uint16_t(timer_count - m_last_timer_count);
	m_last_timer_count = timer_count;
	m_last_tics += elapsed_tics;
	return m_last_tics;
}

// Render game (menu, world) state into affine buffers
IWRAM_CODE
void Game::Render()
{
	m_newFrame = m_world.Render(m_renderParams);
}

IWRAM_CODE
void Game::FlipAffineBuffer()
{
	sys.VBlankIntrWait();

	if (m_newFrame) {
		isr::renderParams = m_renderParams;
	}
}
