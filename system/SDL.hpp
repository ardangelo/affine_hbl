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

class SDLImpl;

class SDL
{
public: // types
	class DMA
	{
	public: // types
		using Source = void const*;
		using Dest = void*;
		struct Control : public io_val<Control, vram::dma_control> {
			using io_base = io_val<Control, vram::dma_control>;
			using io_base::operator=;
			using io_base::operator|=;
			static inline auto apply(vram::dma_control const raw) {
				return raw;
			}
		};

	public: // members
		Source source;
		Dest dest;
		Control control;

	public: // interface
		void RunTransfer();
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
			vram::timer_control::Freq const& freq);
		void checkAndRunOverflow(size_t timer_number);
		void timerThread(size_t timer_number);

	public: // interface
		Timers();
		~Timers();

		void SetInitial(size_t timer_number, uint16_t initial);
		uint16_t GetCount(size_t timer_number) const;
		void SetFreq(size_t timer_number, vram::timer_control::Freq const& freq);
		void SetCascade(size_t timer_number, bool value);
		void SetIrq(size_t timer_number, bool value);
		void Start(size_t timer_number);
		void Stop(size_t timer_number);
	};

	class TimerData
	{
	private: // members
		Timers& m_timers;
		size_t m_timer_number;

	public: // interface
		TimerData(Timers& timers, size_t timer_number);
		TimerData& operator= (uint16_t data);
		uint16_t Get() const;
	};

	class TimerControl
	{
	private: // members
		Timers& m_timers;
		size_t m_timer_number;

	public: // interface
		TimerControl(Timers& timers, size_t timer_number);
		TimerControl& operator= (vram::timer_control const& control);
	};

public: // system members

	static inline constexpr auto screenWidth  = 240;
	static inline constexpr auto screenHeight = 160;

	overlay<vram::disp_control, uint16_t> dispControl;

	overlay<vram::disp_status, uint16_t> dispStat;

	overlay<uint16_t, uint16_t> vcount;

	overlay<vram::bg_control, uint16_t> bg2Control;

	overlay<vram::affine::P_elem, int16_t> bg2Pa;
	overlay<vram::affine::P_elem, int16_t> bg2Pb;
	overlay<vram::affine::P_elem, int16_t> bg2Pc;
	overlay<vram::affine::P_elem, int16_t> bg2Pd;

	overlay<vram::affine::dx_elem, int32_t> bg2dxx;

	overlay<vram::affine::dx_elem, int32_t> bg2dxy;

	overlay<vram::win_horz, uint16_t> win0Horz;
	overlay<vram::win_horz, uint16_t> win1Horz;
	overlay<vram::win_vert, uint16_t> win0Vert;
	overlay<vram::win_vert, uint16_t> win1Vert;

	overlay<vram::win_in, uint16_t> winIn;
	overlay<vram::win_out_obj, uint16_t> winOutObj;

	overlay<vram::blend_control, uint16_t> blendControl;
	overlay<vram::blend_alpha, uint16_t> blendAlpha;
	overlay<uint16_t, uint16_t> blendFade;

	DMA dma3;
	DMA::Dest& dma3Dest;
	DMA::Source& dma3Source;
	DMA::Control& dma3Control;

	Timers timers;
	TimerData timer0Data;
	TimerControl timer0Control;
	TimerData timer1Data;
	TimerControl timer1Control;
	TimerData timer2Data;
	TimerControl timer2Control;
	TimerData timer3Data;
	TimerControl timer3Control;

	vram::ISR irqServiceRoutine;

	overlay<vram::interrupt_mask, uint16_t> biosIrqsRaised;

	overlay<vram::interrupt_mask, uint16_t> irqsEnabled;
	overlay<vram::interrupt_mask, uint16_t> irqsRaised;
	overlay<vram::interrupt_master, uint32_t> irqsEnabledFlag;

	vram::screen_blocks::storage screenBlocks;
	vram::pal_bank::storage palBank;
	vram::char_blocks::storage charBlocks;

private: // helpers

	// Called by PC::VBlankIntrWait implementation
	void runVblank();

	// Called after Vblank interrupts in runVblank
	void runRender();

	// Called after each line rendered in runRender
	void runHblank();

public: // members
	std::unique_ptr<SDLImpl> sdlImpl;
	bool inHblank;

public: // system interface
	void VBlankIntrWait();
	void PumpEvents(event::Queue& queue);

public: // interface
	SDL();
	~SDL();

	void DrawPx(int colPx, int rowPx, int r, int g, int b);

}; // struct PC
