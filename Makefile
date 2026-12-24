ROMNAME := main
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)

CXXFLAGS := -I. -std=c++17 -g -O3 -Wall -Wextra -fno-strict-aliasing
GBA_SPECS := -specs=gba_mb.specs
GBA_RARCH := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork -mthumb
GBA_IARCH := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork -marm -mlong-calls
GBA_CXXFLAGS := -I$(DEVKITPRO)/libgba/include -DSYS_GBA -fno-exceptions -fno-non-call-exceptions -fno-rtti -fno-threadsafe-statics
GBA_LDFLAGS := $(GBA_SPECS) -Wl,-Map,$(ROMNAME).map -L$(DEVKITPRO)/libgba/lib -lgba
TARGETS := $(ROMNAME).gba
SDL_CONFIG := $(shell command -v sdl2-config 2>/dev/null)
ifneq (,$(SDL_CONFIG))
SDL_CXXFLAGS := $(shell $(SDL_CONFIG) --cflags) -DSYS_SDL -fsanitize=address
SDL_LDFLAGS := $(shell $(SDL_CONFIG) --libs) -fsanitize=address
TARGETS += $(ROMNAME)-sdl.exe
endif
ifneq (,$(SELF_TEST))
GBA_CXXFLAGS += -DSELF_TEST
endif
ifneq (,$(BENCHMARK))
GBA_CXXFLAGS += -DRENDER_BENCHMARK
endif
ifneq (,$(DIVISION_TRACE))
GBA_CXXFLAGS += -DDIVISION_TRACE
endif
ifneq (,$(DIVISION_BENCHMARK))
GBA_CXXFLAGS += -DDIVISION_BENCHMARK
endif
ifneq (,$(STACK_USAGE))
GBA_CXXFLAGS += -fstack-usage
endif

HEADERS := event.hpp register.hpp system/Optimize.hpp system/System.hpp system/GBA.hpp math/Fp.hpp math/Angle.hpp \
	math/division.hpp math/trig.hpp game/BSP.hpp game/Sprites.hpp system/ActorTiles.hpp system/RenderCode.hpp \
	game/SoftwareRenderer.hpp game/Lighting.hpp game/VistaPalette.hpp game/TileStream.hpp game/SurfaceTextures.hpp game/World.hpp game/Game.hpp game/Benchmark.hpp \
	game/generated/doorway_map.gen.hpp game/generated/demo_assets.gen.hpp
COMMON_SOURCES := main.cpp game/Game.cpp game/Game.iwram.cpp game/Benchmark.cpp \
	game/World.cpp game/World.iwram.cpp game/BSP.iwram.cpp game/Sprites.cpp game/SideWalls.cpp game/Portal.cpp \
	math/division.iwram.cpp math/division_benchmark.iwram.cpp \
	math/division_self_test.cpp math/trig_self_test.cpp
GBA_OBJS := $(COMMON_SOURCES:%.cpp=%.gba.o) math/trig.asm.gba.o math/division.asm.gba.o
SDL_OBJS := $(COMMON_SOURCES:%.cpp=%.sdl.o) game/SoftwareRenderer.sdl.o system/SDL.sdl.o

.PHONY: all check clean check-gba-link generate viewer viewer-test
%.sdl.o: %.cpp $(HEADERS) system/SDL.hpp
	g++ $(CXXFLAGS) $(SDL_CXXFLAGS) -c $< -o $@

$(ROMNAME)-sdl.exe: $(SDL_OBJS)
	g++ $(SDL_OBJS) $(SDL_LDFLAGS) -o $@
# Move only local .text into the two devkitARM overlays. Shared COMDAT
# helpers, explicit .iwram and cold code stay available in both phases.
game/BSP.iwram.gba.o: OVERLAY = 0
game/Sprites.gba.o: OVERLAY = 1
game/BSP.iwram.gba.o game/Sprites.gba.o: %.gba.o: %.cpp $(HEADERS)
	arm-none-eabi-g++ $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_IARCH) -c $< -o $@
	arm-none-eabi-objcopy --rename-section .text=.iwram$(OVERLAY) $@
%.iwram.gba.o: %.iwram.cpp $(HEADERS)
	arm-none-eabi-g++ $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_IARCH) -c $< -o $@
game/SideWalls.gba.o game/Portal.gba.o: %.gba.o: %.cpp $(HEADERS)
	arm-none-eabi-g++ $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_IARCH) -c $< -o $@
%.gba.o: %.cpp $(HEADERS)
	arm-none-eabi-g++ $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_RARCH) -c $< -o $@
%.asm.gba.o: %.gba.s
	arm-none-eabi-g++ $(GBA_CXXFLAGS) $(GBA_IARCH) -x assembler-with-cpp -c $< -o $@

$(ROMNAME).elf: $(GBA_OBJS)
	arm-none-eabi-g++ $(GBA_OBJS) $(GBA_RARCH) $(GBA_LDFLAGS) -o $@
$(ROMNAME).gba: $(ROMNAME).elf
	arm-none-eabi-objcopy -O binary $< $@
	gbafix $@ -t$(ROMNAME)
	# The BIOS multiboot payload is transmitted in 16-byte units.
	python3 -c "from pathlib import Path; p = Path('$@'); p.open('ab').write(bytes(-p.stat().st_size % 16))"

check-gba-link: $(ROMNAME).elf
	python3 tools/check_gba_link.py --elf $(ROMNAME).elf --map $(ROMNAME).map --objdump arm-none-eabi-objdump

generate:
	python3 tools/generate_demo_assets.py
	python3 tools/compile_map.py --map maps/doorway.json --assets maps/demo-assets.json \
		--json game/generated/doorway.json --header game/generated/doorway_map.gen.hpp \
		--analysis game/generated/doorway.analysis.json

check:
	python3 -m unittest tools/test_compile_map.py tools/test_assets.py
	$(MAKE) -C tests check

viewer:
	cd tools/bsp-viewer && bun run build
viewer-test:
	cd tools/bsp-viewer && bun run test

clean:
	$(MAKE) -C tests clean
	rm -f $(GBA_OBJS) $(SDL_OBJS) $(ROMNAME).elf $(ROMNAME).gba $(ROMNAME).map $(ROMNAME)-sdl.exe

.PHONY: sprite-probe
sprite-probe:
	g++ $(CXXFLAGS) -DSYS_SDL -DRENDER_BENCHMARK $(PROBE_FLAGS) \
		tools/probe_portal_coverage.cpp game/BSP.iwram.cpp game/World.cpp game/World.iwram.cpp \
		game/Sprites.cpp game/SideWalls.cpp game/Portal.cpp math/division.iwram.cpp -o tests/sprite_probe.exe
	./tests/sprite_probe.exe

.PHONY: pixel-probe
pixel-probe:
	@g++ $(CXXFLAGS) -DSYS_SDL -DRENDER_BENCHMARK tools/probe_pixels.cpp \
		game/BSP.iwram.cpp game/World.cpp game/World.iwram.cpp game/Sprites.cpp \
		game/SideWalls.cpp game/Portal.cpp game/SoftwareRenderer.cpp math/division.iwram.cpp \
		-o tests/pixel_probe.exe
	@./tests/pixel_probe.exe
