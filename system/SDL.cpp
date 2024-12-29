#include <cassert>

#include "SDL.hpp"

#include <SDL.h>

class SDLImpl
{
public: // members
	std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer;
	std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window;

public: // interface

	SDLImpl()
		: renderer{nullptr, SDL_DestroyRenderer}
		, window{nullptr, SDL_DestroyWindow}
	{
		SDL_Init(SDL_INIT_VIDEO);

		{ SDL_Renderer *rawRenderer = nullptr;
		  SDL_Window   *rawWindow   = nullptr;

			SDL_CreateWindowAndRenderer(SDL::screenWidth + 400, SDL::screenHeight + 400, 0, &rawWindow, &rawRenderer);
			assert(rawRenderer != nullptr);
			renderer = {rawRenderer, SDL_DestroyRenderer};
			window = {rawWindow, SDL_DestroyWindow};
		}

		SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 0);
		SDL_RenderClear(renderer.get());
	}

	~SDLImpl()
	{
		SDL_Quit();
	}

	void WaitNextFrame()
	{}

	void PumpEvents(event::Queue& queue)
	{
		SDL_Event event_in;

		if (!SDL_PollEvent(&event_in)) {
			return;
		}
		if (event_in.type == SDL_QUIT) {
			exit(0);
		}

		if ((event_in.type == SDL_KEYUP)
		 || (event_in.type == SDL_KEYDOWN)) {

			if (event_in.key.repeat) {
				return;
			}

			auto event_out = event::InputEvent
				{ .action = (event_in.type == SDL_KEYUP)
					? event::InputAction::KeyUp
					: event::InputAction::KeyDown
			};

			auto event_data = ioram::keyinput{};

			switch (event_in.key.keysym.sym) {
			case SDLK_UP: event_data.up = 1; break;
			case SDLK_DOWN: event_data.down = 1; break;
			case SDLK_LEFT: event_data.left = 1; break;
			case SDLK_RIGHT: event_data.right = 1; break;
			}

			event_out.data = *(uint16_t*)(&event_data);

			queue.push_back(std::move(event_out));
		}
	}

	void DrawPx(int colPx, int rowPx, int r, int g, int b)
	{
		SDL_SetRenderDrawColor(renderer.get(), 8 * r, 8 * g, 8 * b, 0xff);
		SDL_RenderDrawPoint(renderer.get(), colPx, rowPx);
	}

	void UpdateDisplay()
	{
		SDL_RenderPresent(renderer.get());
	}

};


void SDL::DMA::RunTransfer()
{
	auto const originalDest = dest;

	auto const adjustPointer = [](auto const adj, auto const pointer, auto const chunkSize) {
		using Ad = vram::dma_control::Adjust;

		switch ((Ad)adj) {
		case Ad::Increment: return pointer + chunkSize;
		case Ad::Decrement: return pointer - chunkSize;
		case Ad::None:      return pointer + 0;
		case Ad::Reload:    return pointer + chunkSize; // Not valid for source
		default: std::terminate();
		}
	};

	for (uint32_t i = 0; i < control.Get().count; i++) {
		auto const chunkSize = (control.Get().chunkSize == vram::dma_control::ChunkSize::Bits16)
			? 2
			: 4;

		for (int i = 0; i < chunkSize; i++) {
			((char*)dest)[i] = ((char const*)source)[i];
		}

		dest   = adjustPointer(control.Get().destAdjust,   (char*)dest,   chunkSize);
		source = adjustPointer(control.Get().sourceAdjust, (char const*)source, chunkSize);
	}

	if (control.Get().destAdjust == vram::dma_control::Adjust::Reload) {
		dest = originalDest;
	}

	// TODO: DMA IRQ
}


constexpr int SDL::Timers::freq_to_period_ns(vram::timer_control::Freq const& freq)
{
	if (freq == vram::timer_control::Freq::One) {
		return 60; // 59.59
	} else if (freq == vram::timer_control::Freq::SixtyFour) {
		return 3815;
	} else if (freq == vram::timer_control::Freq::TwoFiftySix) {
		return 15259;
	} else { // TenTwentyFour
		return 61035;
	}
}

void SDL::Timers::checkAndRunOverflow(size_t timer_number)
{
	if (m_counts[timer_number] == std::numeric_limits<uint16_t>::max()) {
		if (m_raiseIrqs[timer_number]) {
			/* not supported */
		}

		if ((timer_number < 3) && m_cascades[timer_number + 1]) {
			m_counts[timer_number + 1]++;
		}

		m_counts[timer_number] = m_initials[timer_number];
	}
}

void SDL::Timers::timerThread(size_t timer_number)
{
	auto last_update = std::chrono::high_resolution_clock::now();

	// Can timer frequency be updated while it's running?
	auto period_ns = freq_to_period_ns(m_freqs[timer_number]);

	while (true) {
		if (!m_enabled[timer_number]) {
			return;
		}

		if (!m_cascades[timer_number]) {

			auto now = std::chrono::high_resolution_clock::now();
			auto remaining_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_update).count();

			while (remaining_ns > period_ns) {
				remaining_ns -= period_ns;

				m_counts[timer_number]++;

				checkAndRunOverflow(timer_number);
			}

			last_update = now - std::chrono::nanoseconds(remaining_ns);

		} else {
			checkAndRunOverflow(timer_number);
		}
	}
}

SDL::Timers::Timers()
	: m_freqs{}
	, m_cascades{}
	, m_raiseIrqs{}
	, m_enabled{}
	, m_initials{}
	, m_counts{}
	, m_threads{}
{}

SDL::Timers::~Timers() {
	for (size_t i = 0; i < 4; i++) {
		m_enabled[i] = false;
		m_threads[i].join();
	}
}

void SDL::Timers::SetInitial(size_t timer_number, uint16_t initial)
{
	m_initials[timer_number] = initial;
}

uint16_t SDL::Timers::GetCount(size_t timer_number) const
{
	return m_counts[timer_number];
}

void SDL::Timers::SetFreq(size_t timer_number, vram::timer_control::Freq const& freq)
{
	m_freqs[timer_number] = freq;
}

void SDL::Timers::SetCascade(size_t timer_number, bool value)
{
	m_cascades[timer_number] = value;
}

void SDL::Timers::SetIrq(size_t timer_number, bool value)
{
	if (value) {
		throw std::runtime_error("timer IRQ not supported");
	}
}

void SDL::Timers::Start(size_t timer_number)
{
	if (!m_enabled[timer_number]) {
		m_counts[timer_number] = m_initials[timer_number];
		m_enabled[timer_number] = true;
		m_threads[timer_number] = std::thread(&Timers::timerThread,
			this, timer_number);
	}
}

void SDL::Timers::Stop(size_t timer_number)
{
	if (m_enabled[timer_number]) {
		m_enabled[timer_number] = false;
		m_threads[timer_number].join();
	}
}

SDL::TimerData::TimerData(Timers& timers, size_t timer_number)
	: m_timers{timers}
	, m_timer_number{timer_number}
{}

SDL::TimerData& SDL::TimerData::operator= (uint16_t data)
{
	m_timers.SetInitial(m_timer_number, data);
	return *this;
}

uint16_t SDL::TimerData::Get() const {
	return m_timers.GetCount(m_timer_number);
}

SDL::TimerControl::TimerControl(Timers& timers, size_t timer_number)
	: m_timers{timers}
	, m_timer_number{timer_number}
{}

SDL::TimerControl& SDL::TimerControl::operator= (vram::timer_control const& control)
{
	m_timers.SetFreq(m_timer_number,
		vram::timer_control::Freq(control.freq));
	m_timers.SetCascade(m_timer_number, control.cascade);
	m_timers.SetIrq(m_timer_number, control.raiseIrq);

	if (control.enabled) {
		m_timers.Start(m_timer_number);
	} else {
		m_timers.Stop(m_timer_number);
	}

	return *this;
}

void SDL::VBlankIntrWait()
{
	vcount = 0;

	for (int rowPx = 0; rowPx < screenWidth; rowPx++) {
		runRenderLine(rowPx);
		runHblank();

		// Vcount contains the last scanline that was drawn
		vcount = vcount.Get() + 1;
	}

	runVblank();

	sdlImpl->WaitNextFrame();
}

void SDL::PumpEvents(event::Queue& queue)
{
	sdlImpl->PumpEvents(queue);
}

void SDL::runRenderLine(int rowPx)
{
	auto const getBgColorIdx = [&](vram::bg_control const& bgControl, int colPxScreen, int rowPxScreen) {

		auto const getMapHeight = [this](auto const& dispControl,
			vram::bg_control::MapSize const mapSize) {
			return 64;
		};

		auto const getMapWidth = [this](auto const& dispControl,
			vram::bg_control::MapSize const mapSize) {
			return 64;
		};

		auto const applyAffineTxX = [this](auto const& Pa, auto const& Pb,
			auto const& dxx, int colPx, int rowPx) {

			// May not be the correct behavior, though the wording of the
			// spec implies that writing to dxy in Hblank only adjust dxy
			auto const colPxP = (Pa.Get() * colPx
				+ Pb.Get() * rowPx + dxx.Get()) >> 8;

			return colPxP;
		};
		auto const applyAffineTxY = [this](auto const& Pc, auto const& Pd,
			auto const& dxy, int colPx, int rowPx) {

			// Assume that dxy was updated during Hblank and adjust
			// its offset
			auto const rowPxP = (Pc.Get() * colPx
					+ Pd.Get() * (rowPx - vcount.Get()) + dxy.Get()) >> 8;

			return rowPxP;
		};

		auto const sbb = bgControl.screenBlockBase;
		auto const cbb = bgControl.charBlockBase;

		auto const mapWidth = getMapWidth(dispControl,
			(vram::bg_control::MapSize)bgControl.mapSize);
		auto const mapHeight = getMapHeight(dispControl,
			(vram::bg_control::MapSize)bgControl.mapSize);

		auto const mod = [](auto a, auto b) {
			auto const c = a % b; return (c < 0) ? c + b : c;
		};

		auto const colPxIn = mod(colPxScreen, 8 * mapWidth);
		auto const rowPxIn = mod(rowPxScreen, 8 * mapHeight);

		auto const colPx = mod(applyAffineTxX(bg2Pa, bg2Pb, bg2dxx,
			colPxIn, rowPxIn), 8 * mapWidth);
		auto const rowPx = mod(applyAffineTxY(bg2Pc, bg2Pd, bg2dxy,
			colPxIn, rowPxIn), 8 * mapHeight);

		auto const colTile     = colPx / 8;
		auto const colTileOffs = colPx % 8;

		auto const rowTile     = rowPx / 8;
		auto const rowTileOffs = rowPx % 8;

		auto const screenEntryIdx = colTile + (rowTile * mapWidth);
		auto const screenEntry = ((uint8_t*)&screenBlocks[sbb])[screenEntryIdx];

		auto const charBlock = charBlocks[cbb][screenEntry];

		auto const px = colTileOffs + (rowTileOffs * 8);
		auto const colorIdx = ((uint8_t*)charBlock.buf)[px];

		return colorIdx;
	};

	for (int colPx = 0; colPx < screenWidth; colPx++) {

		auto const win_enabled = dispControl->win0Enabled || dispControl->win1Enabled;
		auto const render_in_win0 = dispControl->win0Enabled
			&& (win0Horz->left <= colPx) && (colPx < win0Horz->right)
			&& (win0Vert->top  <= rowPx) && (rowPx < win0Vert->bottom);
		auto const render_in_win1 = dispControl->win1Enabled
			&& (win0Horz->left <= colPx) && (colPx < win0Horz->right)
			&& (win0Vert->top  <= rowPx) && (rowPx < win0Vert->bottom);
		auto const render_in_win = render_in_win0 || render_in_win1;

		// Select BG control sources based on enable / window / priority
		auto const [bg_controls, bg_controls_end] = [this,
			win_enabled, render_in_win]() {

			// Build background priority list
			auto bg_controls = std::array<vram::bg_control, 4>{};
			size_t next_bg_control = 0;
			for (uint16_t priority = 0; priority < 4; priority++) {

				// Background 2
				auto const bg2_in_win
					= (render_in_win && (winIn->win0_bg2 || winIn->win1_bg2))
					|| (!render_in_win && winOutObj->out_bg2);
				if (dispControl->bg2Enabled
				 && (!win_enabled || (win_enabled && bg2_in_win))
				 && (bg2Control->priority == priority)) {
					bg_controls[next_bg_control++] = bg2Control.Get();
				}

				if (dispControl->bg0Enabled || dispControl->bg1Enabled
				 || dispControl->bg3Enabled || dispControl->objEnabled
				 || dispControl->mode != vram::disp_control::VideoMode::Aff2) {
				 	// Not implemented
					assert(false);
				}
			}

			return std::make_tuple(bg_controls, next_bg_control);
		}();

		auto const blendAndDrawColor = [this, colPx, rowPx](uint16_t color) {
			auto const blendBlack = [this](uint16_t x) {
				return x * ((1 << 4) - blendFade.Get()) / (1 << 4);
			};

			// Extract RGB
			auto r = (color >>  0) & 0x1f;
			auto g = (color >>  5) & 0x1f;
			auto b = (color >> 10) & 0x1f;

			// Only support blend to black right now
			if (blendControl->mode == vram::blend_control::Mode::Black) {
				r = blendBlack(r);
				g = blendBlack(g);
				b = blendBlack(b);
			}

			sdlImpl->DrawPx(colPx, rowPx, r, g, b);
		};

		// Draw default background color
		sdlImpl->DrawPx(colPx, rowPx, 0, 0, 0);

		// Render each BG in reverse priority order
		for (size_t i = 0; i < bg_controls_end; i++) {
			auto const& bgControl = bg_controls[bg_controls_end - (i + 1)];
			if (auto const colorIdx = getBgColorIdx(bgControl, colPx, rowPx)) {

				blendAndDrawColor(palBank[colorIdx]);
			}
		}
	}
}

void SDL::runHblank()
{
	inHblank = true;

	// TODO: should hblank DMA run before or after user interrupt?
	if ((dma3.control.Get().timing == vram::dma_control::Timing::Hblank)
	 && (dma3.control.Get().enabled)) {
		dma3.RunTransfer();
	}

	// TODO: determine if this is the right blank repeat behavior
	if (dma3.control.Get().repeatAtBlank == false) {
		dma3.control.Get().enabled = false;
	}

	if (irqsEnabledFlag->enabled) {
		if (irqsEnabled->hblank) {
			irqsRaised->hblank = 1;

			irqServiceRoutine();

			biosIrqsRaised->hblank = 0;
			irqsRaised->hblank = 0;
		}
	}

	inHblank = false;
}

void SDL::runVblank()
{
	if (irqsEnabledFlag->enabled) {
		if (irqsEnabled->vblank) {
			irqsRaised->vblank = 1;
			irqServiceRoutine();
			biosIrqsRaised->vblank = 0;
			irqsRaised->vblank = 0;
		}
	}

	sdlImpl->UpdateDisplay();
}

SDL::SDL()
	: dispControl{}
	, dispStat{}
	, vcount{}

	, bg2Control{}
	, bg2Pa{}
	, bg2Pb{}
	, bg2Pc{}
	, bg2Pd{}
	, bg2dxx{}
	, bg2dxy{}

	, win0Horz{}
	, win1Horz{}
	, win0Vert{}
	, win1Vert{}

	, winIn{}
	, winOutObj{}

	, blendControl{}
	, blendAlpha{}
	, blendFade{}

	, dma3{}
	, dma3Dest{dma3.dest}
	, dma3Source{dma3.source}
	, dma3Control{dma3.control}

	, timers{}
	, timer0Data{timers, 0}
	, timer0Control{timers, 0}
	, timer1Data{timers, 1}
	, timer1Control{timers, 1}
	, timer2Data{timers, 2}
	, timer2Control{timers, 2}
	, timer3Data{timers, 3}
	, timer3Control{timers, 3}

	, irqServiceRoutine{nullptr}
	, biosIrqsRaised{}
	, irqsEnabled{}
	, irqsRaised{}
	, irqsEnabledFlag{}

	, screenBlocks{}
	, palBank{}
	, charBlocks{}

	, sdlImpl{std::make_unique<SDLImpl>()}
	, inHblank{false}
{}

SDL::~SDL()
{}

void SDL::DrawPx(int colPx, int rowPx, int r, int g, int b)
{
	sdlImpl->DrawPx(colPx, rowPx, r, g, b);
}
