# Invoke from the repository root with make -f trials/wall-detail/Makefile.
.DEFAULT_GOAL := trial
override GB := build/wall-detail/$(if $(BENCHMARK),timer,release)
OUT := build/wall-detail
PROFILE_DIR := $(OUT)/atlas
SHOP_GAME := 1
include Makefile
CXXFLAGS += -DWALL_DETAIL
ATLAS := $(PROFILE_DIR)/game/generated/demo_assets.gen.hpp
$(ATLAS): trials/wall-detail/compile.py trials/wall-detail/shopfront.py tools/generate_demo_assets.py maps/doorway.json maps/demo-assets.json gfx/lava-castle/*.png
	python3 $<
$(GBA_OBJS): $(ATLAS) trials/wall-detail/Makefile
.PHONY: trial
trial: $(GB)/main.gba
	python3 tools/check_gba_link.py --turn-overlay --reserve 24576 --elf $(GB)/main.elf --map $(GB)/main.map --rom $<

NATIVE := $(CORE) game/render/SoftwareRenderer.cpp system/Hud.cpp
build/wall-detail/capture: $(ATLAS) trials/turn-tiled/capture.cpp $(NATIVE) game/render/ElbowRaster.hpp system/RunnerTiles.hpp
	g++ $(CXXFLAGS) trials/turn-tiled/capture.cpp $(NATIVE) -o $@
.PHONY: compare baseline-rom
baseline-rom:
	$(MAKE) main.gba check-gba-link
build/wall-detail/baseline: trials/turn-tiled/capture.cpp $(NATIVE) game/render/ElbowRaster.hpp
	g++ $(filter-out -DWALL_DETAIL -I$(PROFILE_DIR),$(CXXFLAGS)) $(filter %.cpp,$^) -o $@
compare: trial baseline-rom build/wall-detail/capture build/wall-detail/baseline
	python3 trials/wall-detail/compare.py

# Mirror the product harness in the isolated output directory. The native
# tests, Wasm packer and parity replay all use paths relative to that root.
.PHONY: browser verify profile
browser: $(ATLAS)
	mkdir -p $(OUT)/tools/play $(OUT)/build/shop/study
	cp tools/play/pack.py tools/play/play.html tools/play/replay.mjs $(OUT)/tools/play
	emcc -std=c++17 -O3 -I$(PROFILE_DIR) -I. -DSHOP_GAME -DWALL_DETAIL -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		tools/play/host.cpp $(NATIVE) -sSTANDALONE_WASM --no-entry \
		-Wl,--export=preview -Wl,--export=restart -Wl,--export=advance -Wl,--export=paint \
		-Wl,--export=readStatus -Wl,--export=readRoom -Wl,--export=readTurn -Wl,--export=readBearing \
		-Wl,--export-memory -o $(OUT)/build/shop/shop.wasm
	python3 $(OUT)/tools/play/pack.py
verify: browser
	g++ $(CXXFLAGS) -O2 -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
		tests/renderer_tests.cpp $(NATIVE) -o $(OUT)/test
	cd $(OUT) && ./test steady && ./test handheld && bun tools/play/replay.mjs --study
profile: trial
	$(MAKE) -f trials/wall-detail/Makefile BENCHMARK=1 trial
	python3 trials/wall-detail/measure.py


.PHONY: stress parity
stress: trial
	python3 tools/generate_mgba_scenarios.py --elf $(GB)/main.elf --out $(OUT)/scenarios
	python3 tools/regression.py --stress --rom $(GB)/main.gba --elf $(GB)/main.elf
parity: trial
	python3 trials/turn-tiled/parity.py --wall-detail
