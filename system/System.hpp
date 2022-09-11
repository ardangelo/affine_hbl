#pragma once

// GBA defines
#if defined(SYS_GBA)

#include "system/GBA.hpp"

using Sys = GBA;

#define IWRAM_CODE __attribute__((section(".iwram"), long_call))
#define IWRAM_DATA __attribute__((section(".iwram")))
#define dbgprintf(...)
#define dbgassert(...)

#elif defined(SYS_SDL)
#include <cstdio>
#include <cassert>

#include "system/SDL.hpp"

using Sys = SDL;

#define IWRAM_CODE
#define IWRAM_DATA
#define dbgprintf fprintf
#define dbgassert assert

#endif

extern Sys sys;
