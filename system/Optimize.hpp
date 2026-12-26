#pragma once

// Tune individual ARM hot loops without changing host or Wasm compiler flags.
#ifdef SYS_GBA
// The multiboot CRT clears .sbss in EWRAM. No bytes are transmitted.
#define EWRAM_BSS __attribute__((section(".sbss")))
#ifdef SHOP_LONGPLAY
// The CRT has relocated resident code before any foreground writes.
// Objects here must be assigned before first read.
#define EWRAM_SCRATCH __attribute__((section(".reused")))
#define ELBOW_CODE __attribute__((noinline))
#else
#define EWRAM_SCRATCH EWRAM_BSS
#define ELBOW_CODE GBA_COLD_CODE
#endif
#define GBA_OPTIMIZE(...) __attribute__((optimize(__VA_ARGS__)))
// The multiboot linker places ordinary .text in *.iwram.o in IWRAM.
// Keep the near-clip fallback out of that limited region.
#define GBA_COLD_CODE __attribute__((section(".ewram.slow"), noinline))
#else
#define EWRAM_BSS
#define EWRAM_SCRATCH
#define ELBOW_CODE
#define GBA_COLD_CODE
#define GBA_OPTIMIZE(...)
#endif
