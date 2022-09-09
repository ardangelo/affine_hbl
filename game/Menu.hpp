#pragma once

#include "World.hpp"

class Menu
{
private: // members
	bool m_active;

public: // interface
	constexpr Menu()
		: m_active{false}
	{}

public: // responder
	bool Respond(event::KeyState const& keyState);

	template <typename Any>
	bool Respond(Any&&) { return false; }

public: // ticker
	void Tick();
};
