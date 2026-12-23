#pragma once

// Tune individual ARM hot loops without changing host or Wasm compiler flags.
#ifdef SYS_GBA
#define GBA_OPTIMIZE(...) __attribute__((optimize(__VA_ARGS__)))
#else
#define GBA_OPTIMIZE(...)
#endif
