#pragma once

#include "math.hpp"
#include "vram.hpp"

#include "system/System.hpp"

class World
{
public: // types
	enum class Mode : uint32_t
	{
		InGame
	};

	struct Cmd
	{
		coord_fp dcx, dcy, dcz;
		Angle dtheta;
	};

	struct Camera
	{
	public: // members
		coord_fp D;
		coord_fp x, y, z;
		Angle theta;

	public: // interface
		Camera();

	public: // ticker
		void Tick(Cmd const& cmd);
	};

private: // members
	Mode m_mode;

	// Built up over the course of Respond calls and applied during Tick
	Cmd m_incompleteCmd;

public: // tickers
	Camera m_camera;

public: // interface
	World();

	// Render map into affine buffers
	IWRAM_CODE bool Render(
		std::array<RenderParams, Sys::screenHeight>& renderParams);

public: // responder
	bool Respond(event::KeyState const& key);

	template <typename Any>
	bool Respond(Any&&) { return false; }

public: // ticker
	void Tick();
};
