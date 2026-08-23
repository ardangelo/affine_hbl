#pragma once

// GBA defines
#if defined(SYS_GBA)

#include "system/GBA.hpp"

using Sys = GBA;

#define IWRAM_CODE __attribute__((section(".iwram"), long_call))
#define IWRAM_DATA __attribute__((section(".iwram")))
#define EWRAM_DATA __attribute__((section(".ewram")))
#define dbgprintf(...) ((void)0)
#define dbgassert(...) ((void)0)

#elif defined(SYS_SDL)
#include <cstdio>
#include <cassert>

#include "system/SDL.hpp"

using Sys = SDL;

#define IWRAM_CODE
#define IWRAM_DATA
#define EWRAM_DATA
#define dbgprintf printf
#define dbgassert assert

#endif

extern Sys sys;
