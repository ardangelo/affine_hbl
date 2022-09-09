#pragma once

#include "System/system.hpp"

#include "math.hpp"
#include "event.hpp"

#include "Projector.hpp"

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
		coord_fp x, y, z;
		Angle theta;

	public: // interface
		constexpr Camera()
			: x{0}
			, y{0}
			, z{0}
			, theta{0}
		{}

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
	constexpr World()
		: m_mode{Mode::InGame}
		, m_incompleteCmd{}
		, m_camera{}
	{}

	// Render map into affine buffers
	IWRAM_CODE void Render(RenderBuffer& renderParams);

public: // responder
	bool Respond(event::KeyState const& key);

	template <typename Any>
	bool Respond(Any&&) { return false; }

public: // ticker
	void Tick();
};
