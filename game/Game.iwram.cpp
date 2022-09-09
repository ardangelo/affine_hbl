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
	auto irqsHandled = Sys::irqsRaised & Sys::irqsEnabled;
	Sys::biosIrqsRaised |= irqsHandled;

	if (irqsHandled.hblank) {
		auto vcount = Sys::vcount.Get();
		if (vcount < Sys::screenHeight) {

			// Vcount contains the last scanline that was drawn
			// Set the parameters for the next scanline now
			auto h = (vcount == (Sys::screenHeight - 1)) ? 0 : (vcount + 1);

			Sys::bg2Pa = renderParams[h].Pa;
			Sys::bg2dxx = renderParams[h].dx[0];
			Sys::bg2dxy = renderParams[h].dx[1];
			Sys::win0Horz = renderParams[h].win0Horz;
			Sys::blendFade = renderParams[h].blendFade;
		}
	}

	Sys::irqsRaised = irqsHandled;
}

IWRAM_CODE
void install()
{
	Sys::irqServiceRoutine = isr;
	Sys::irqsEnabled = vram::interrupt_mask
		{ .vblank = 1
		, .hblank = 1
	};
	Sys::irqsEnabledFlag = interruptsEnabled;
}

} // namespace irq

uint32_t TicTimer::GetTime()
{
	// Maximum of 0xffff backed-up tics between GetTime calls
	auto timer_count = Sys::timer3Data.Get();
	auto elapsed_tics = uint16_t(timer_count - m_last_timer_count);
	m_last_timer_count = timer_count;
	m_last_tics += elapsed_tics;
	return m_last_tics;
}

// Render game (menu, world) state into affine buffers
IWRAM_CODE
void Game::Render()
{
	m_world.Render(m_renderParams);
}

IWRAM_CODE
void Game::FlipAffineBuffer() const
{
	Sys::VBlankIntrWait();

	isr::renderParams = m_renderParams;
}
