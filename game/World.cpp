#include "World.hpp"

// struct Camera

void World::Camera::Think(Cmd const& cmd)
{
	x += cmd.dcx;
	y += cmd.dcy;
}

void World::Camera::Tick(Cmd const& cmd)
{
	Think(cmd);
}

// struct World

World::Cmd World::BuildCmd() const
{
	auto constexpr speed = coord_fp{0x1};

	auto cmd = Cmd{};

	using Ty = event::Key::Type;
	if (m_keydown[Ty::Right]) {
		cmd.dcx += speed;
	}
	if (m_keydown[Ty::Left]) {
		cmd.dcx -= speed;
	}
	if (m_keydown[Ty::Up]) {
		cmd.dcy -= speed;
	}
	if (m_keydown[Ty::Down]) {
		cmd.dcy += speed;
	}

	return cmd;
}

bool World::Respond(event::Key key)
{
	using Ty = event::Key::Type;
	using St = event::Key::State;

	switch (key.state) {

	case St::On:
		switch (key.type) {
			case Ty::Pause:
				return true;

			default:
				m_keydown[key.type] = true;
				return true;
		}

	case St::Off:
		m_keydown[key.type] = false;
		return false;

	}
}

void World::Tick(World::Cmd const& cmd)
{
	if (m_mode == Mode::InGame) {
		m_camera.Tick(cmd);
	}
}
