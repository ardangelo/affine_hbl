#pragma once

#include "math.hpp"
#include "event.hpp"

#include "BSP.hpp"

class World
{
public: // types
	struct Cmd
	{
		coord_fp dcx, dcy;
	};

	enum class Mode : uint32_t
	{
		InGame
	};

	struct Camera
	{
	public: // members
		coord_fp x, y, z;
		angle_fp theta;

	public: // interface
		constexpr Camera()
			: x{0}
			, y{0}
			, z{0}
			, theta{0}
		{}

		void Think(Cmd const& cmd);

	public: // ticker
		void Tick(Cmd const& cmd);
	};

private: // members
	bool m_keydown[5];
	Mode m_mode;

public: // tickers
	Camera m_camera;

public: // interface
	constexpr World()
		: m_keydown{}
		, m_mode{Mode::InGame}
		, m_camera{}
	{}

	Cmd BuildCmd() const;

public: // responder
	bool Respond(event::Key key);

	template <typename Any>
	bool Respond(Any&&) { return false; }

public: // ticker
	void Tick(Cmd const& cmd);
};
