# Invoke from the repository root with make -f trials/runner64/Makefile.
.DEFAULT_GOAL := trial
override GB := build/runner64/$(if $(BENCHMARK),timer,release)
include Makefile
CXXFLAGS += -DRUNNER64 -Ibuild/runner64
ART64 := build/runner64/runner_art.hpp
$(ART64): trials/runner64/compile.py gfx/lava-castle/runner64.png gfx/lava-castle/actors.png game/generated/doorway.json
	python3 $<
$(GB)/game/render/Sprites.gba.o: $(ART64)
.PHONY: trial
trial: $(GB)/main.gba
	python3 tools/check_gba_link.py --turn-overlay --reserve 24576 --elf $(GB)/main.elf --map $(GB)/main.map --rom $<

NATIVE64 := $(CORE) game/render/SoftwareRenderer.cpp system/Hud.cpp
build/runner64/capture: $(ART64) trials/turn-tiled/capture.cpp $(NATIVE64) trials/runner64/Runner.hpp system/RunnerTiles.hpp
	g++ $(CXXFLAGS) trials/turn-tiled/capture.cpp $(NATIVE64) -o $@
.PHONY: compare baseline-rom
baseline-rom:
	$(MAKE) main.gba check-gba-link
build/runner64/baseline: trials/turn-tiled/capture.cpp $(NATIVE64)
	g++ $(filter-out -DRUNNER64,$(CXXFLAGS)) $^ -o $@
compare: trial baseline-rom build/runner64/capture build/runner64/baseline
	python3 trials/runner64/compare.py

# Mirror the product harness in the isolated output directory. The native
# tests, Wasm packer and parity replay all use paths relative to that root.
OUT64 := build/runner64
.PHONY: browser verify profile
browser: $(ART64)
	mkdir -p $(OUT64)/tools/play $(OUT64)/build/shop/study
	cp tools/play/pack.py tools/play/play.html tools/play/replay.mjs $(OUT64)/tools/play
	emcc -std=c++17 -O3 -I. -DSHOP_GAME -DRUNNER64 -I$(OUT64) -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		tools/play/host.cpp $(NATIVE64) -sSTANDALONE_WASM --no-entry \
		-Wl,--export=preview -Wl,--export=restart -Wl,--export=advance -Wl,--export=paint \
		-Wl,--export=readStatus -Wl,--export=readRoom -Wl,--export=readTurn -Wl,--export=readBearing \
		-Wl,--export-memory -o $(OUT64)/build/shop/shop.wasm
	python3 $(OUT64)/tools/play/pack.py
verify: browser
	g++ $(CXXFLAGS) -O2 -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
		tests/renderer_tests.cpp $(NATIVE64) -o $(OUT64)/test
	cd $(OUT64) && ./test steady && ./test handheld && bun tools/play/replay.mjs --study
profile: trial
	$(MAKE) -f trials/runner64/Makefile BENCHMARK=1 trial
	python3 trials/runner64/measure.py
