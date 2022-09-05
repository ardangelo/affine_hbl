#pragma once

// GBA defines
#if defined(__gba)

#include "system/GBA.hpp"

using Sys = GBA;

#define IWRAM_CODE __attribute__((section(".iwram"), long_call))
#define define dbgprintf(...)

#elif defined(__sdl)
#include <cstdio>

#include "system/SDL.hpp"

using Sys = SDL;

#define IWRAM_CODE
#define dbgprintf fprintf

#elif defined(__bmp)
#include <cstdio>

#include "system/BMP.hpp"

using Sys = BMP;

#define IWRAM_CODE
#define dbgprintf fprintf

#endif
