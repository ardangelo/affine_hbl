#include "game/Game.hpp"

Sys sys{};
IWRAM_DATA Game game{};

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

		dbgprintf(stdout, "\n");
	}

	return 0;
}
