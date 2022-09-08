#include "game/Game.hpp"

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
		dbgprintf(stdout, "time: %u\n", game.GetTime());

		//game.Simulate();
		game.Render();
		game.FlipAffineBuffer();

		dbgprintf(stdout, "\n");
	}

	return 0;
}
