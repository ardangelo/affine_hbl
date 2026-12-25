# Also support make -C trials/sump07 [gba|mgba|play|...].
ifeq ($(wildcard game/core.sources),)
.DEFAULT_GOAL := gba
.PHONY: gba
gba $(filter-out gba,$(MAKECMDGOALS)):
	$(MAKE) -C ../.. -f trials/sump07/Makefile $@
else
TRIAL := trials/sump07
OUT := build/sump07
CORE := $(TRIAL)/encounter.cpp $(TRIAL)/player.cpp $(shell cat game/core.sources) game/render/SoftwareRenderer.cpp
FLAGS := -std=c++17 -O3 -I$(OUT)/profile -I. -fno-exceptions -fno-rtti -fno-threadsafe-statics

.PHONY: play model reference art profile wasm check pack
play: wasm
	$(MAKE) -f $(TRIAL)/Makefile pack

.PHONY: player
player:
	ALSOFT_DRIVERS=null blender -b --factory-startup --python-exit-code 1 --python $(TRIAL)/player_model.py
	python3 $(TRIAL)/bake_player.py

model:
	mkdir -p $(OUT)/cache/thumbnails/large
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup --python-exit-code 1 --python $(TRIAL)/model.py

reference:
	mkdir -p $(OUT)/cache
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b $(TRIAL)/masters/Warden.blend \
		-S 'Turntable sheet' -o "$(CURDIR)/$(OUT)/reference" -F PNG -f 1
	mv $(OUT)/reference0001.png $(OUT)/reference.png

art: reference
	python3 $(TRIAL)/art.py

profile:
	python3 $(TRIAL)/prepare.py

wasm: profile
	emcc $(FLAGS) $(TRIAL)/host.cpp $(CORE) -sSTANDALONE_WASM --no-entry \
		-Wl,--export=restart -Wl,--export=advance -Wl,--export=paint -Wl,--export=readStatus \
		-Wl,--export-memory -o $(OUT)/shift.wasm

pack:
	python3 $(TRIAL)/pack.py

$(OUT)/check: profile
	g++ $(FLAGS) $(TRIAL)/check.cpp $(CORE) -o $@

check: $(OUT)/check
	$(OUT)/check

.PHONY: study
study: $(OUT)/check
	mkdir -p $(OUT)/study $(OUT)/cache/thumbnails/large
	$(OUT)/check steady
	$(OUT)/check handheld
	python3 $(TRIAL)/study.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/study_blend.py

.PHONY: curves
curves: profile
	mkdir -p $(OUT)/curves $(OUT)/cache/thumbnails/large
	g++ $(FLAGS) $(TRIAL)/curve_probe.cpp $(CORE) -o $(OUT)/curves/probe
	python3 $(TRIAL)/compare_curves.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/curves_blend.py

# Compare two sets of recorded artifacts without rebuilding the reference ROM.
.PHONY: pitch
pitch:
	python3 $(TRIAL)/pitch_review.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/curves_blend.py -- --pitch

.PHONY: translation
translation:
	python3 $(TRIAL)/translation_review.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/curves_blend.py -- --translation

.PHONY: optics
optics:
	python3 $(TRIAL)/optics_review.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/curves_blend.py -- --optics

.PHONY: rigs
rigs: profile
	mkdir -p $(OUT)/rigs
	g++ $(FLAGS) $(TRIAL)/rigs_probe.cpp game/play/CameraMotion.cpp -o $(OUT)/rigs/probe
	python3 $(TRIAL)/rigs_review.py
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null blender -b --factory-startup \
		--python-exit-code 1 --python $(TRIAL)/rigs_blend.py

.PHONY: review
review: check
	ALSOFT_DRIVERS=null SDL_AUDIODRIVER=dummy blender -b --factory-startup --python-exit-code 1 --python $(TRIAL)/review.py

.PHONY: export verify
export:
	python3 $(TRIAL)/art.py --from-documents

verify: review
	node $(TRIAL)/replay.mjs

.PHONY: sheet
sheet: check
	python3 $(TRIAL)/sheet.py

# Hand the engine Makefile an alternate entry point and private profile.
DEVKITPRO ?= /opt/devkitpro
export PATH := $(DEVKITPRO)/devkitARM/bin:$(DEVKITPRO)/tools/bin:$(PATH)
.PHONY: gba mgba timing
gba timing: profile
	$(MAKE) -f $(TRIAL)/Makefile build-rom BENCHMARK=$(if $(filter timing,$@),1,)

GB := $(OUT)/$(if $(BENCHMARK),timing,gba)
.PHONY: build-rom
build-rom:
	$(MAKE) GB=$(GB) PROFILE_DIR=$(OUT)/profile ROMNAME=SUMP07 \
		ENTRY="$(TRIAL)/main.cpp $(TRIAL)/encounter.cpp $(TRIAL)/player.cpp $(TRIAL)/system/Hud.cpp" $(GB)/main.gba
	python3 tools/check_gba_link.py --rom $(GB)/main.gba --elf $(GB)/main.elf \
		--map $(GB)/main.map --objdump arm-none-eabi-objdump
	cp $(GB)/main.gba $(OUT)/Sump07$(if $(BENCHMARK),-timing).gba

mgba: gba timing
	python3 $(TRIAL)/measure.py
endif
