ifeq ($(wildcard game/core.sources),)
.DEFAULT_GOAL := check
.PHONY: check
check $(filter-out check,$(MAKECMDGOALS)):
	$(MAKE) -C ../.. -f trials/kl2/Makefile $@
else
T := trials/kl2
export KL2_MODE ?= dual
ifneq ($(KL2_MODE),$(filter dual single aligned open canopy offset chain terrain,$(KL2_MODE)))
$(error KL2_MODE must be dual, single, aligned, open, canopy, offset, chain or terrain)
endif
CHAIN := $(filter chain terrain,$(KL2_MODE))
COMPARISON := $(if $(CHAIN),,$(T)/Runtime.iwram.cpp)
OUT := build/kl2$(if $(filter dual,$(KL2_MODE)),,/$(KL2_MODE))
PROFILE := $(OUT)/profile
CORE := $(shell cat game/core.sources) game/render/SoftwareRenderer.cpp
FLAGS := -std=c++17 -O3 -I$(PROFILE) -I. -fno-exceptions -fno-rtti -fno-threadsafe-statics
DEVKITPRO ?= /opt/devkitpro
export PATH := $(DEVKITPRO)/devkitARM/bin:$(DEVKITPRO)/tools/bin:$(PATH)
BLENDER ?= blender
.PHONY: profile check gba mgba stress inspect blend compare
.PHONY: scale production
profile:
	python3 $(T)/prepare.py
scale:
	KL2_MODE=chain python3 $(T)/scale.py
production:
	KL2_MODE=chain python3 $(T)/production.py --native
	KL2_MODE=chain python3 $(T)/production.py --rail
check: profile
	g++ $(FLAGS) $(T)/host.cpp $(COMPARISON) $(CORE) -o $(OUT)/check
	cd $(OUT) && ./check
ifeq ($(CHAIN),)
	python3 $(T)/captures.py
endif
gba: profile
	$(MAKE) GB=$(OUT)/gba PROFILE_DIR=$(PROFILE) ROMNAME=LASTCOPY ENTRY="$(T)/main.cpp $(COMPARISON)" $(OUT)/gba/main.gba
	python3 tools/check_gba_link.py $(if $(CHAIN),--turn-overlay) \
	  $(if $(shell grep -s -w TURN_CROWD $(PROFILE)/turn_profile.hpp),--crowd) --rom $(OUT)/gba/main.gba --elf $(OUT)/gba/main.elf --map $(OUT)/gba/main.map --objdump arm-none-eabi-objdump
	cp $(OUT)/gba/main.gba $(OUT)/LastCopy.gba
ifneq ($(CHAIN),)
mgba: gba check
ifeq ($(KL2_MODE),terrain)
	python3 $(T)/terrain_probe.py
endif
	python3 $(T)/chain_replay.py
stress: mgba
	python3 $(T)/chain_replay.py --stress
.PHONY: moving heights handicam swing swing-compare
swing-compare: swing handicam
	python3 $(T)/swing_movie.py
swing: profile
	python3 $(T)/handicam.py --swing --stress
handicam: profile
	python3 $(T)/handicam.py --stress
heights: mgba
	python3 $(T)/chain_replay.py --heights
moving: stress
	python3 $(T)/chain_replay.py --moving
compare: mgba
ifeq ($(KL2_MODE),terrain)
	python3 $(T)/terrain_probe.py --plot
endif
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
