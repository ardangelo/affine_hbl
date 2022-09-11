#include "system/System.hpp"

#include "Game.hpp"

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

// struct TicTimer

TicTimer::TicTimer()
	: m_last_tics{0}
	, m_last_timer_count{0}
{
	sys.timer3Data = 0x0;
	sys.timer3Control = vram::timer_control
		{ .cascade = true
		, .enabled = true
	};

	// Count every 2 frames
	sys.timer2Data = -550;
	sys.timer2Control = vram::timer_control
		{ .freq = vram::timer_control::Freq::TenTwentyFour
		, .enabled = true
	};
}

// struct Game

void Game::pumpAndRespondEvents()
{
	// Queue to fill on each game tic
	auto eventQueue = event::Queue{};

	// Fill events
	sys.PumpEvents(eventQueue);

	// Drain events
	while (!eventQueue.empty()) {
		auto const ev = eventQueue.pop_front();

		if (std::visit(Responder{m_menu}, ev)) {
			continue;
		}

		std::visit(Responder{m_world}, ev);
	}
}

void Game::runTickers()
{
	m_menu.Tick();
	m_world.Tick();
}

uint32_t Game::GetTime()
{
	return m_ticTimer.GetTime();
}

Game::Game()
	: m_ticTimer{}
	, m_last_tic_simulated{0}

	, m_renderParams{}
	, m_newFrame{false}

	, m_menu{}
	, m_world{}
{
	// Set up display control for render
	sys.dispControl = vram::disp_control
		{ .mode = vram::disp_control::VideoMode::Aff2
		, .bg2Enabled = 1
		, .win0Enabled = 1
	};

	// Set up window control for render
	sys.winIn = vram::win_in { .win0_bg2 = 1, .win0_colorEffect = 1 };
	sys.winOutObj = vram::win_out_obj {};
	sys.win0Vert = vram::win_vert{ .bottom = Sys::screenHeight, .top = 0 };
	sys.blendControl = vram::blend_control{ .top_bg2 = 1,
		.mode = vram::blend_control::Mode::Black };

	// Clear unused affine controls for render
	sys.bg2Pb = 0;
	sys.bg2Pc = 0;
	sys.bg2Pd = 0;

	// Set up interrupt servicing
	sys.dispStat = vram::disp_status
		{ .vblankIrqEnabled = 1
		, .hblankIrqEnabled = 1
	};
	isr::install();
}

void Game::Simulate()
{
	auto current_tic = m_ticTimer.GetTime();

	if (m_last_tic_simulated < current_tic) {
		dbgprintf(stderr, "Simulating %u tics\n",
			current_tic - m_last_tic_simulated);
	}

	for (uint32_t tic = m_last_tic_simulated + 1; tic <= current_tic; tic++) {
		pumpAndRespondEvents();
	}

	runTickers();

	m_last_tic_simulated = current_tic;
}

