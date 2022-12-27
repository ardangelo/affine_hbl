#include "game/Game.hpp"

Sys sys{};
IWRAM_DATA Game game{};

extern "C" {

int
#ifdef _WIN32
WinMain
#else
main
#endif
(int argc, char const* argv[])
{
	while (true) {
		game.Simulate();
		game.Render();
		game.FlipAffineBuffer();

		dbgprintf("\n");
	}

	return 0;
}

} // extern "C"
