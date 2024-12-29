#pragma once

#include "math/math.hpp"
#include "vram.hpp"

#include "system/System.hpp"

static constexpr auto H = int32_t{Sys::screenHeight};
static constexpr auto W = int32_t{Sys::screenWidth};

class World
{
public: // types

	struct InputState
	{
		ioram::keyinput pressedKeys;
	};

	struct Cmd
	{
		coord_fp dcx, dcy, dcz;
	};

	struct Camera
	{
	public: // members
		D_fp D;
		coord_fp x, y, z;
		Angle fovTop, fovBottom;

	public: // interface
		Camera();
		void setFov(D_fp D);
		Angle clipFov(Angle a) const;

	public: // ticker
		void Tick(Cmd const& cmd);
	};

private: // members
	// Sampled during Respond and applied during Ticks
	InputState m_inputState;

public: // tickers
	Camera m_camera;

public: // interface
	World();

	// Render map into affine buffers
	IWRAM_CODE bool Render(
		std::array<RenderParams, Sys::screenHeight>& renderParams);

public: // responder
	bool Respond(event::InputEvent const& event);

	template <typename Any>
	bool Respond(Any&&) { return false; }

public: // ticker
	void Tick();
};
