ifeq ($(wildcard game/core.sources),)
.DEFAULT_GOAL := check
.PHONY: check
check $(filter-out check,$(MAKECMDGOALS)):
	$(MAKE) -C ../.. -f trials/kl2/Makefile $@
else
T := trials/kl2
export KL2_MODE ?= dual
ifneq ($(KL2_MODE),$(filter dual single aligned open canopy offset chain,$(KL2_MODE)))
$(error KL2_MODE must be dual, single, aligned, open, canopy, offset or chain)
endif
OUT := build/kl2$(if $(filter dual,$(KL2_MODE)),,/$(KL2_MODE))
PROFILE := $(OUT)/profile
CORE := $(shell cat game/core.sources) game/render/SoftwareRenderer.cpp
FLAGS := -std=c++17 -O3 -I$(PROFILE) -I. -fno-exceptions -fno-rtti -fno-threadsafe-statics
DEVKITPRO ?= /opt/devkitpro
export PATH := $(DEVKITPRO)/devkitARM/bin:$(DEVKITPRO)/tools/bin:$(PATH)
BLENDER ?= blender
.PHONY: profile check gba mgba stress inspect blend compare
profile:
	python3 $(T)/prepare.py
check: profile
	g++ $(FLAGS) $(T)/host.cpp $(T)/Runtime.iwram.cpp $(CORE) -o $(OUT)/check
	cd $(OUT) && ./check
ifneq ($(KL2_MODE),chain)
	python3 $(T)/captures.py
endif
gba: profile
	$(MAKE) GB=$(OUT)/gba PROFILE_DIR=$(PROFILE) ROMNAME=LASTCOPY ENTRY="$(T)/main.cpp $(T)/Runtime.iwram.cpp" $(OUT)/gba/main.gba
	python3 tools/check_gba_link.py $(if $(filter chain,$(KL2_MODE)),--turn-overlay) --rom $(OUT)/gba/main.gba --elf $(OUT)/gba/main.elf --map $(OUT)/gba/main.map --objdump arm-none-eabi-objdump
	cp $(OUT)/gba/main.gba $(OUT)/LastCopy.gba
ifeq ($(KL2_MODE),chain)
mgba: gba check
	python3 $(T)/chain_replay.py
stress: mgba
	python3 $(T)/chain_replay.py --stress
.PHONY: moving heights
heights: mgba
	python3 $(T)/chain_replay.py --heights
moving: stress
	python3 $(T)/chain_replay.py --moving
compare: mgba
	python3 $(T)/chain_movie.py
else
mgba: gba check
	python3 $(T)/replay.py
stress: mgba
	python3 $(T)/stress.py
blend: check
	mkdir -p $(OUT)/cache/thumbnails/large
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null $(BLENDER) -t 3 -b --factory-startup --python-exit-code 1 --python $(T)/inspector.py
compare: blend
	XDG_CACHE_HOME="$(CURDIR)/$(OUT)/cache" ALSOFT_DRIVERS=null $(BLENDER) -t 3 -b $(OUT)/SubMarket.blend --python-exit-code 1 --python $(T)/review.py
	python3 $(T)/compare.py
inspect: check
	ALSOFT_DRIVERS=null $(BLENDER) --factory-startup --python $(T)/inspector.py
endif
endif
