#pragma once

#include <memory>
#include <thread>
#include <chrono>
#include <stdexcept>

#include "register.hpp"
#include "vram.hpp"
#include "event.hpp"

template <typename T, typename Base>
class overlay
{
	static_assert(sizeof(Base) == sizeof(T));

	T storage;

public:
	T Get() const {
		return storage;
	}

	void Set(T const& val) {
		storage = val;
	}

	constexpr explicit operator Base() const {
		return Get();
	}

	auto& operator=(T const& val) {
		Set(val);
		return *this;
	}

	auto& operator|= (T const& val) {
		*reinterpret_cast<Base*>(&storage)
			|= *reinterpret_cast<Base const*>(&val);
		return *this;
	}

	constexpr T operator& (T const& val) const {
		auto result = *reinterpret_cast<Base const*>(&storage);
		result &= *reinterpret_cast<Base const*>(&val);
		return *reinterpret_cast<T*>(&result);
	}

	constexpr T operator& (overlay<T, Base> const& rhs) const {
		auto result = *reinterpret_cast<Base const*>(&storage);
		result &= *reinterpret_cast<Base const*>(&rhs.storage);
		return *reinterpret_cast<T*>(&result);
	}

	constexpr T* operator-> () {
		return &storage;
	}
};

template <typename Applier, typename Value>
struct io_val
{
	Value value;

	template <typename T>
	auto& operator= (T const raw) {
		value = raw;
		value = Applier::apply(value);
		return *this;
	}

	template <typename T>
	auto& operator|= (T const raw) {
		value = value | raw;
		value = Applier::apply(value);
		return *this;
	}

	auto& Get() {
		return value;
	}

	auto const& Get() const {
		return value;
	}
};

template <typename DrawImpl_>
class PC
{
public: // types
	using DrawImpl = DrawImpl_;

	class DMA
	{
	public: // members
		using Source = void const*;
		Source source;

		using Dest = void*;
		Dest dest;

		struct Control : public io_val<Control, vram::dma_control> {
			using io_base = io_val<Control, vram::dma_control>;
			using io_base::operator=;
			using io_base::operator|=;
			static inline auto apply(vram::dma_control const raw) {
				return raw;
			}
		} control;

	public: // interface
		void runTransfer();
	};

	class Timers
	{
	private: // members
		std::array<vram::timer_control::Freq, 4> m_freqs;
		std::array<bool, 4> m_cascades;
		std::array<bool, 4> m_raiseIrqs;
		std::array<bool, 4> m_enabled;
		std::array<uint16_t, 4> m_initials;
		std::array<uint16_t, 4> m_counts;

		std::array<std::thread, 4> m_threads;

	private: // callbacks

		constexpr static int freq_to_period_ns(
			vram::timer_control::Freq const& freq) {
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

		void checkAndRunOverflow(size_t timer_number) {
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

		void timerThread(size_t timer_number) {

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

	public: // interface
		constexpr Timers() : m_freqs{}, m_cascades{}, m_raiseIrqs{}, m_enabled{},
			m_initials{}, m_counts{}, m_threads{} {}

		auto setInitial(size_t timer_number, uint16_t initial) {
			m_initials[timer_number] = initial;
		}

		auto getCount(size_t timer_number) const {
			return m_counts[timer_number];
		}

		void setFreq(size_t timer_number, vram::timer_control::Freq const& freq) {
			m_freqs[timer_number] = freq;
		}

		void setCascade(size_t timer_number, bool value) {
			m_cascades[timer_number] = value;
		}

		void setIrq(size_t timer_number, bool value) {
			if (value) {
				throw std::runtime_error("timer IRQ not supported");
			}
		}

		void start(size_t timer_number) {
			if (!m_enabled[timer_number]) {
				m_counts[timer_number] = m_initials[timer_number];
				m_enabled[timer_number] = true;
				m_threads[timer_number] = std::thread(&Timers::timerThread,
					this, timer_number);
			}
		}

		void stop(size_t timer_number) {
			if (m_enabled[timer_number]) {
				m_enabled[timer_number] = false;
				m_threads[timer_number].join();
			}
		}

		~Timers() {
			for (size_t i = 0; i < 4; i++) {
				m_enabled[i] = false;
				m_threads[i].join();
			}
		}
	};

	class TimerData
	{
	private: // members
		Timers* m_timers;
		size_t m_timer_number;

	public: // interface
		TimerData(Timers* timers, size_t timer_number)
			: m_timers{timers}, m_timer_number{timer_number}
		{}

			auto& operator= (uint16_t data) {
				m_timers->setInitial(m_timer_number, data);
				return *this;
			}

			uint16_t Get() const {
				return m_timers->getCount(m_timer_number);
			}
	};

	class TimerControl
	{
	private: // members
		Timers* m_timers;
		size_t m_timer_number;

	public: // interface
		TimerControl(Timers* timers, size_t timer_number)
			: m_timers{timers}, m_timer_number{timer_number}
		{}

		auto& operator= (vram::timer_control const& control) {

			m_timers->setFreq(m_timer_number,
				vram::timer_control::Freq(control.freq));
			m_timers->setCascade(m_timer_number, control.cascade);
			m_timers->setIrq(m_timer_number, control.raiseIrq);

			if (control.enabled) {
				m_timers->start(m_timer_number);
			} else {
				m_timers->stop(m_timer_number);
			}

			return *this;
		}
	};

private: // helpers

	// Track Hblank status
	static inline auto inHblank = false;

	// Called by PC::VBlankIntrWait implementation
	static void runVblank();

	// Called after Vblank interrupts in runVblank
	static void runRender();

	// Called after each line rendered in runRender
	static void runHblank();

public: // static members

	static inline constexpr auto screenWidth  = 240;
	static inline constexpr auto screenHeight = 160;

	static inline auto dispControl
		= overlay<vram::disp_control, uint16_t>{};

	static inline auto dispStat
		= overlay<vram::disp_status, uint16_t>{};

	static inline auto vcount = overlay<uint16_t, uint16_t>{};

	static inline auto bg2Control
		= overlay<vram::bg_control, uint16_t>{};

	static inline auto bg2Pa
		= overlay<vram::affine::P_elem, int16_t>{};
	static inline auto bg2Pb
		= overlay<vram::affine::P_elem, int16_t>{};
	static inline auto bg2Pc
		= overlay<vram::affine::P_elem, int16_t>{};
	static inline auto bg2Pd
		= overlay<vram::affine::P_elem, int16_t>{};

	static inline auto bg2dxx
		= overlay<vram::affine::dx_elem, int32_t>{};

	static inline auto bg2dxy
		= overlay<vram::affine::dx_elem, int32_t>{};

	static inline auto win0Horz
		= overlay<vram::win_horz, uint16_t>{};
	static inline auto win1Horz
		= overlay<vram::win_horz, uint16_t>{};
	static inline auto win0Vert
		= overlay<vram::win_vert, uint16_t>{};
	static inline auto win1Vert
		= overlay<vram::win_vert, uint16_t>{};

	static inline auto winIn
		= overlay<vram::win_in, uint16_t>{};
	static inline auto winOutObj
		= overlay<vram::win_out_obj, uint16_t>{};

	static inline auto blendControl
		= overlay<vram::blend_control, uint16_t>{};
	static inline auto blendAlpha
		= overlay<vram::blend_alpha, uint16_t>{};
	static inline auto blendFade
		= overlay<uint16_t, uint16_t>{};

	static inline auto  dma3 = DMA{};
	static inline auto& dma3Dest    = dma3.dest;
	static inline auto& dma3Source  = dma3.source;
	static inline auto& dma3Control = dma3.control;

	static inline auto timers = Timers{};
	static inline auto timer0Data = TimerData{&timers, 0};
	static inline auto timer0Control = TimerControl{&timers, 0};
	static inline auto timer1Data = TimerData{&timers, 1};
	static inline auto timer1Control = TimerControl{&timers, 1};
	static inline auto timer2Data = TimerData{&timers, 2};
	static inline auto timer2Control = TimerControl{&timers, 2};
	static inline auto timer3Data = TimerData{&timers, 3};
	static inline auto timer3Control = TimerControl{&timers, 3};

	static inline auto irqServiceRoutine = (void(*)(void)){nullptr};

	static inline auto biosIrqsRaised
		= overlay<vram::interrupt_mask, uint16_t>{};

	static inline auto irqsEnabled
		= overlay<vram::interrupt_mask, uint16_t>{};
	static inline auto irqsRaised
		= overlay<vram::interrupt_mask, uint16_t>{};
	static inline auto irqsEnabledFlag
		= overlay<vram::interrupt_master, uint32_t>{};

	static inline auto palBank = vram::pal_bank::storage{};
	static inline auto screenBlocks = vram::screen_blocks::storage{};
	static inline auto charBlocks   = vram::char_blocks::storage{};

public: // sys interface

	static void VBlankIntrWait()
	{
		runVblank();

		DrawImpl::waitNextFrame();
	}

	static void PumpEvents(event::Queue& queue)
	{
		DrawImpl::pumpEvents(queue);
	}

}; // struct PC

template <typename DrawImpl>
void PC<DrawImpl>::DMA::runTransfer()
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

template <typename DrawImpl>
void PC<DrawImpl>::runRender()
{
	auto const getBgColorIdx = [&](vram::bg_control const& bgControl, int colPxScreen, int rowPxScreen) {

		auto const getMapHeight = [](auto const& dispControl, vram::bg_control::MapSize const mapSize) {
			return 64;
		};

		auto const getMapWidth = [](auto const& dispControl, vram::bg_control::MapSize const mapSize) {
			return 64;
		};

		auto const applyAffineTxX = [](auto const& Pa, auto const& Pb,
			auto const& dxx, int colPx, int rowPx) {

			// May not be the correct behavior, though the wording of the
			// spec implies that writing to dxy in Hblank only adjust dxy
			auto const colPxP = (Pa.Get() * colPx
				+ Pb.Get() * rowPx + dxx.Get()) >> 8;

			return colPxP;
		};
		auto const applyAffineTxY = [](auto const& Pc, auto const& Pd,
			auto const& dxy, int colPx, int rowPx) {

			// Assume that dxy was updated during Hblank and adjust
			// its offset
			auto const rowPxP = (Pc.Get() * colPx
					+ Pd.Get() * (rowPx - vcount.Get()) + dxy.Get()) >> 8;

			return rowPxP;
		};

		auto const sbb = bgControl.screenBlockBase;
		auto const cbb = bgControl.charBlockBase;

		auto const mapWidth = getMapWidth(dispControl, (vram::bg_control::MapSize)bgControl.mapSize);
		auto const mapHeight = getMapHeight(dispControl, (vram::bg_control::MapSize)bgControl.mapSize);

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

	for (int rowPx = 0; rowPx < screenHeight; rowPx++) {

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
			auto const [bg_controls, bg_controls_end] = [win_enabled, render_in_win]() {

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

			auto const drawColor = [colPx, rowPx](uint16_t color) {
				auto const r = (color >>  0) & 0x1f;
				auto const g = (color >>  5) & 0x1f;
				auto const b = (color >> 10) & 0x1f;

				DrawImpl::drawPx(colPx, rowPx, r, g, b);
			};

			// Draw default background color
			drawColor(0);

			// Render each BG in reverse priority order
			for (size_t i = 0; i < bg_controls_end; i++) {
				auto const& bgControl = bg_controls[bg_controls_end - (i + 1)];
				if (auto const colorIdx = getBgColorIdx(bgControl, colPx, rowPx)) {
					drawColor(palBank[colorIdx]);
				}
			}
		}

		runHblank();
	}

	DrawImpl::updateDisplay();
}

template <typename DrawImpl>
void PC<DrawImpl>::runHblank()
{
	inHblank = true;

	// TODO: should hblank DMA run before or after user interrupt?
	if ((dma3.control.Get().timing == vram::dma_control::Timing::Hblank)
	 && (dma3.control.Get().enabled)) {
		dma3.runTransfer();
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

	vcount = vcount.Get() + 1;

	inHblank = false;
}

template <typename DrawImpl>
void PC<DrawImpl>::runVblank()
{
	if (irqsEnabledFlag->enabled) {
		if (irqsEnabled->vblank) {
			irqsRaised->vblank = 1;
			irqServiceRoutine();
			biosIrqsRaised->vblank = 0;
			irqsRaised->vblank = 0;
		}
	}

	vcount = 0;

	runRender();
}