#pragma once
#include <cstdint>

// One aligned word per tic. The main loop writes the command. The audio
// interrupts publish a bit for each actor still playing in the mixer.
extern "C" volatile uint32_t radioCommand;
extern "C" volatile unsigned activeOwner;
namespace audio {
// Bits 6 and 7 select the music bus independently of effect and gain fields.
enum Music : unsigned { WorldMusic=0, Menu=64, Silent=128, Caught=192, MusicMask=192 };
}
#ifdef SYS_GBA
namespace pearl {
void tick();
void refill();
}
#endif
