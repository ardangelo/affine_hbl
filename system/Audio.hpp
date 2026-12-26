#pragma once
#include <cstdint>

// One aligned word per tic. The main loop writes the command. The audio
// interrupts publish a bit for each actor still playing in the mixer.
extern "C" volatile uint32_t radioCommand;
extern "C" volatile unsigned activeOwner;
#ifdef SYS_GBA
namespace pearl {
void tick();
void refill();
}
#endif
