#pragma once

// GBA defines
#if defined(SYS_GBA)

#include "system/GBA.hpp"

#include "console.hpp"

using Sys = GBA;

#define IWRAM_CODE __attribute__((section(".iwram"), long_call))
#define IWRAM_DATA __attribute__((section(".iwram")))
#define dbgprintf nocash_printf
#define dbgassert nocash_break

#elif defined(SYS_SDL)
#include <cstdio>
#include <cassert>

#include "system/SDL.hpp"

using Sys = SDL;

#define IWRAM_CODE
#define IWRAM_DATA
#define dbgprintf printf
#define dbgassert assert

#endif

extern Sys sys;
