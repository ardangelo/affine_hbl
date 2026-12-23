#pragma once

// Tune individual ARM hot loops without changing host or Wasm compiler flags.
#ifdef SYS_GBA
// The multiboot CRT clears .sbss in EWRAM. No bytes are transmitted.
#define EWRAM_BSS __attribute__((section(".sbss")))
#define GBA_OPTIMIZE(...) __attribute__((optimize(__VA_ARGS__)))
// The multiboot linker places ordinary .text in *.iwram.o in IWRAM.
// Keep the near-clip fallback out of that limited region.
#define GBA_COLD_CODE __attribute__((section(".ewram.slow"), noinline))
#else
#define EWRAM_BSS
#define GBA_COLD_CODE
#define GBA_OPTIMIZE(...)
#endif
