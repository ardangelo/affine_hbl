.DEFAULT_GOAL := all
ROMNAME := main
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)

CXXFLAGS := $(if $(PROFILE_DIR),-I$(PROFILE_DIR)) -I. -std=c++17 -g -O3 -Wall -Wextra -fno-strict-aliasing
GBA_SPECS := -specs=gba_mb.specs
GBA_RARCH := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork -mthumb
GBA_IARCH := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork -marm -mlong-calls
GBA_CXXFLAGS := -I$(DEVKITPRO)/libgba/include -DSYS_GBA -fno-exceptions -fno-non-call-exceptions -fno-rtti -fno-threadsafe-statics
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

CORE := $(shell cat game/core.sources)
ENTRY ?= main.cpp
SHOP_GAME ?= $(if $(PROFILE_DIR),,1)
ifneq ($(strip $(SHOP_GAME)),)
CXXFLAGS += -DSHOP_GAME
SHOP_HUD := system/Hud.cpp
endif
COMMON_SOURCES := $(ENTRY) $(SHOP_HUD) game/Game.cpp game/Game.iwram.cpp system/Video.cpp system/Video.iwram.cpp game/Benchmark.cpp $(CORE) \
	math/division_benchmark.iwram.cpp math/division_self_test.cpp math/trig_self_test.cpp
ifneq (,$(UNCAPPED))
GBA_CXXFLAGS += -DUNCAPPED
endif
# The integrated pose banks require cartridge storage. Keep the old layout for
# private geometry fixtures and self-tests. CART=0 requests a multiboot audit.
CART ?= $(if $(or $(PROFILE_DIR),$(SELF_TEST),$(DIVISION_BENCHMARK),$(DIVISION_TRACE)),0,$(if $(SHOP_GAME),1,0))
CONFIG := gba$(if $(AUDIO_HOLDOUT),-holdout-$(AUDIO_HOLDOUT))$(if $(UNCAPPED),-uncapped)$(if $(BENCHMARK),-bench)$(if $(SELF_TEST),-self)$(if $(DIVISION_TRACE),-trace)$(if $(DIVISION_BENCHMARK),-div)$(if $(STACK_USAGE),-stack)
# Private profiles and the timing controls keep the silent engine layout.
AUDIO ?= 1
ifeq ($(CONFIG),gba)
ifneq ($(strip $(SHOP_GAME)),)
ifeq ($(strip $(PROFILE_DIR)),)
ifeq ($(AUDIO),1)
SHOP_AUDIO := 1
else
CONFIG := gba-silent
endif
endif
endif
endif
ifeq ($(CART),1)
CONFIG := $(CONFIG)-cart
GBA_CXXFLAGS += -DSHOP_CARTRIDGE
GBA_SPECS = -specs=$(GB)/shop.specs
endif
ifeq ($(LONGPLAY),1)
LIGHTING ?= exposure
ifneq ($(LIGHTING),exposure)
$(error Multiboot requires LIGHTING=exposure)
endif
ifneq ($(AUDIO)$(CART)$(SHOP_GAME),001)
$(error Longplay requires AUDIO=0 CART=0 SHOP_GAME=1)
endif
CONFIG := $(CONFIG)-longplay
GBA_SPECS = -specs=$(GB)/longplay.specs
GBA_CXXFLAGS += -DSHOP_LONGPLAY
PROFILE_INCLUDE := -Ibuild/longplay -DSHOP_EXPOSURE
else
LIGHTING ?= spectrum
ifeq ($(LIGHTING),exposure)
CONFIG := $(CONFIG)-exposure
PROFILE_INCLUDE := -Ibuild/exposure -DSHOP_EXPOSURE
else ifneq ($(LIGHTING),spectrum)
$(error LIGHTING must be spectrum or exposure)
endif
endif
GB := build/$(CONFIG)
GBA_OBJS := $(COMMON_SOURCES:%.cpp=$(GB)/%.gba.o) $(GB)/math/trig.asm.gba.o $(GB)/math/division.asm.gba.o
ifneq ($(SHOP_AUDIO),)
GBA_CXXFLAGS += -DSHOP_AUDIO -I$(GB)/audio
# Preserve the measured overlay and veneer ordering of the audio build.
AUDIO_TAIL := $(addprefix $(GB)/,main.gba.o game/audio/Listener.gba.o system/Video.iwram.gba.o game/render/Turn.iwram.gba.o system/Audio.gba.o)
GBA_OBJS := $(filter-out $(AUDIO_TAIL),$(GBA_OBJS)) $(AUDIO_TAIL)
$(GB)/system/Audio.gba.o: GBA_CXXFLAGS += -Os
$(GB)/system/Audio.gba.o: $(GB)/audio/bank.hpp
$(GB)/game/render/Turn.iwram.gba.o: $(GB)/audio/RadioShelf.hpp
$(GB)/audio/bank.hpp: tools/audio/bank.py tools/audio/fire.py tools/audio/effects.py tools/audio/score.py tools/audio/ambient.py $(wildcard audio/*.json) audio/guards.pcm
	@mkdir -p $(@D)
	python3 -m tools.audio.bank $(@D)
$(GB)/audio/RadioShelf.hpp: tools/audio/shelf.py tools/shopfront.py tools/shop_walls.py game/generated/demo_assets.gen.hpp
	@mkdir -p $(@D)
	python3 -m tools.audio.shelf $(@D)
else
GBA_OBJS := $(filter-out $(GB)/game/audio/Listener.gba.o,$(GBA_OBJS))
endif
# Even an empty ARM object changes linker stub ordering. Preserve the
# original multiboot image for profiles that do not enable cached turns.
TURN_PROFILE := $(if $(SHOP_GAME),shop,$(wildcard $(PROFILE_DIR)/turn_profile.hpp))
ifeq ($(TURN_PROFILE),)
GBA_OBJS := $(filter-out $(GB)/game/render/Turn.iwram.gba.o,$(GBA_OBJS))
endif
SDL_OBJS := $(COMMON_SOURCES:%.cpp=build/sdl/%.o) build/sdl/game/render/SoftwareRenderer.o build/sdl/system/SDL.o
GBA_LDFLAGS := $(GBA_SPECS) -Wl,-Map,$(GB)/main.map -L$(DEVKITPRO)/libgba/lib -lgba

.PHONY: all check clean check-gba-link generate viewer viewer-test
all: $(TARGETS)
ifeq ($(CONFIG),gba-cart)
all: multiboot
endif

build/sdl/system/SDL.o: build/sdl/fire.hpp
build/sdl/fire.hpp: tools/audio/fire.py
	@mkdir -p $(@D)
	python3 -m tools.audio.fire $@

build/sdl/%.o: %.cpp Makefile game/core.sources
	@mkdir -p $(@D)
	g++ $(CXXFLAGS) $(SDL_CXXFLAGS) -MMD -MP -c $< -o $@

$(ROMNAME)-sdl.exe: $(SDL_OBJS)
	g++ $^ $(SDL_LDFLAGS) -o $@

# Let the shop linker discard unused code and tables. The objcopy rules
# below move a whole .text section, so keep those units unsplit.
ifneq ($(strip $(SHOP_GAME)),)
WHOLE_TEXT := $(GB)/game/render/Geometry.iwram.gba.o $(GB)/game/render/Sprites.gba.o \
              $(GB)/math/division_benchmark.iwram.gba.o
$(filter-out $(WHOLE_TEXT) %.asm.gba.o,$(GBA_OBJS)): GBA_CXXFLAGS += -ffunction-sections -fdata-sections
GBA_LDFLAGS += -Wl,--gc-sections

# Size-tune only measured units. The HUD and follow camera need their
# speed settings to finish the outer-lane turn within two refreshes.
SHOP_SIZE_UNITS := game/Game game/World system/Video game/shop/Encounter \
                   game/level/SpatialQuery game/play/Player game/play/Movement \
                   game/play/CameraMotion game/play/PlayerAnimation game/play/Mobj
$(addprefix $(GB)/,$(addsuffix .gba.o,$(SHOP_SIZE_UNITS))): GBA_CXXFLAGS += -Os
endif

include tools/assets.mk

ifeq ($(CART)-$(LIGHTING),1-spectrum)
$(GB)/game/render/Turn.iwram.gba.o: $(GB)/prelit.bin
$(GB)/game/render/Turn.iwram.gba.o: GBA_CXXFLAGS += -DPRELIT_COLUMNS=\"$(GB)/prelit.bin\"
$(GB)/prelit.bin: tools/prelight.cpp game/generated/demo_assets.gen.hpp
	@mkdir -p $(@D)
	g++ -std=c++17 -I. $< -o $(@D)/prelight
	$(@D)/prelight > $@.tmp
	mv $@.tmp $@
endif

ifeq ($(LONGPLAY),1)
# Keep the corner camera and HUD at full speed on the return vault.
LONGPLAY_SPEED := %.iwram.gba.o $(GB)/game/render/Sprites.gba.o $(GB)/system/Hud.gba.o $(GB)/game/shop/Corner.gba.o
$(GB)/game/shop/Corner.gba.o: GBA_CXXFLAGS += -O2
$(filter-out $(LONGPLAY_SPEED),$(GBA_OBJS)): GBA_CXXFLAGS += -Os
endif

# Only local text belongs in the two overlays. Keep COMDAT helpers resident.
$(GB)/game/render/Geometry.iwram.gba.o: OVERLAY = 0
$(GB)/game/render/Sprites.gba.o: OVERLAY = 1
# Keep the renderer's per-function tuning. Limit code growth in the
# actor overlay and the resident video register setup.
$(GB)/game/render/Sprites.gba.o: CXXFLAGS += -O2
$(GB)/system/Video.iwram.gba.o: CXXFLAGS += -Os
$(GB)/math/%_self_test.gba.o: CXXFLAGS += -Os
ifneq (,$(DIVISION_BENCHMARK))
$(GB)/math/division_benchmark.iwram.gba.o: CXXFLAGS += -Os
$(GB)/math/division_benchmark.iwram.gba.o: COLD = 1
endif
# Only the disposable timing probe spends cycles on the audio placeholder.
ifneq ($(AUDIO_HOLDOUT),)
$(GB)/main.gba.o: GBA_CXXFLAGS += -DAUDIO_HOLDOUT=$(AUDIO_HOLDOUT)
endif
$(GB)/%.gba.o: ARCH = $(GBA_RARCH)
$(GB)/%.iwram.gba.o: ARCH = $(GBA_IARCH)
$(GB)/game/shop/Corner.gba.o $(GB)/game/level/Sector.gba.o $(GB)/game/render/Sprites.gba.o $(GB)/game/render/SideWalls.gba.o $(GB)/game/render/Portal.gba.o: ARCH = $(GBA_IARCH)
$(GB)/%.gba.o: %.cpp Makefile game/core.sources
	@mkdir -p $(@D)
	arm-none-eabi-g++ $(PROFILE_INCLUDE) $(CXXFLAGS) $(GBA_CXXFLAGS) $(ARCH) -MMD -MP -c $< -o $@
	$(if $(OVERLAY),arm-none-eabi-objcopy --rename-section .text=.iwram$(OVERLAY) $@)
	$(if $(COLD),arm-none-eabi-objcopy --rename-section .text=.ewram.slow $@)
$(GB)/%.asm.gba.o: %.gba.s Makefile
	@mkdir -p $(@D)
	arm-none-eabi-g++ $(GBA_CXXFLAGS) $(GBA_IARCH) -x assembler-with-cpp -MMD -MP -c $< -o $@

ifeq ($(CART),1)
$(GB)/shop.specs $(GB)/shop.ld &: tools/cartridge.py
	python3 $< $(DEVKITARM)/arm-none-eabi/lib $(GB)
$(GB)/main.elf: $(GB)/shop.specs $(GB)/shop.ld
endif
ifeq ($(LONGPLAY),1)
$(GB)/longplay.specs $(GB)/longplay.ld &: tools/longplay_link.py tools/cartridge.py
	python3 $< $(DEVKITARM)/arm-none-eabi/lib $(GB)
$(GB)/main.elf: $(GB)/longplay.specs $(GB)/longplay.ld
endif
$(GB)/main.elf: $(GBA_OBJS)
	arm-none-eabi-g++ $(GBA_OBJS) $(GBA_RARCH) $(GBA_LDFLAGS) -o $@
$(GB)/main.gba: $(GB)/main.elf
	arm-none-eabi-objcopy -O binary $< $@
	gbafix $@ -t$(ROMNAME)
	# The BIOS multiboot payload is transmitted in 16-byte units.
	python3 -c "from pathlib import Path; p = Path('$@'); p.open('ab').write(bytes(-p.stat().st_size % 16))"

# Refresh the public artifacts even when switching back to a cached configuration.
.PHONY: main.elf main.gba
main.elf: $(GB)/main.elf
	cp $< $(GB)/main.map .
main.gba: main.elf $(GB)/main.gba
	cp $(GB)/main.gba $@

-include $(GBA_OBJS:.o=.d) $(SDL_OBJS:.o=.d)

# Keep the audio allocation available in the product, including its silent control.
AUDIO_RESERVES = $(if $(or $(PROFILE_DIR),$(SHOP_AUDIO)),,$(if $(SHOP_GAME),--audio)) \
                 $(if $(EWRAM_RESERVE),--reserve $(EWRAM_RESERVE)) \
                 $(if $(IWRAM_RESERVE),--iwram-reserve $(IWRAM_RESERVE))
SILENT_DIR = build/gba-silent$(if $(filter 1,$(CART)),-cart)$(if $(filter exposure,$(LIGHTING)),-exposure)
check-gba-link: $(ROMNAME).gba
ifneq ($(SHOP_AUDIO),)
	$(MAKE) AUDIO=0 $(SILENT_DIR)/main.gba
	python3 -m tools.audio.audit $(GB) $(SILENT_DIR)
endif
	python3 tools/check_gba_link.py $(AUDIO_RESERVES) $(if $(filter 1,$(LONGPLAY)),--longplay) $(if $(TURN_PROFILE),--turn-overlay) --rom $(ROMNAME).gba --elf $(ROMNAME).elf --map $(ROMNAME).map --objdump arm-none-eabi-objdump

.PHONY: multiboot longplay longplay-assets longplay-test
multiboot: longplay
longplay-assets: $(LONGPLAY_ASSETS)

longplay: longplay-assets
	$(MAKE) LONGPLAY=1 AUDIO=0 CART=0 LIGHTING=exposure build/gba-silent-longplay/main.gba
	python3 tools/check_gba_link.py --audio --turn-overlay --longplay \
	    --rom build/gba-silent-longplay/main.gba --elf build/gba-silent-longplay/main.elf \
	    --map build/gba-silent-longplay/main.map --objdump arm-none-eabi-objdump
	cp build/gba-silent-longplay/main.gba build/longplay.gba

longplay-test: test-multiboot

PROFILE ?= cartridge
# The report and labeled captures require the two normal release profiles.
ifneq ($(filter asset-report asset-compare,$(MAKECMDGOALS)),)
ifneq ($(CONFIG),gba-cart)
$(error Run asset-report and asset-compare with the default cartridge configuration)
endif
endif
.PHONY: asset-report asset-compare
asset-report: cartridge multiboot
	python3 -m tools.asset_report
asset-compare: cartridge multiboot
	python3 -m tools.asset_compare
.PHONY: cartridge test-cartridge test-multiboot test-parity preview
cartridge: main.gba check-gba-link

FLOOR_ROUTES := shop/approach shop/side shop/alcove shop/exitturn shop/stairwalk shop/direct shop/flank shop/cover shop/clear shop/retreat shop/hall shop/cross shop/hallback shop/glass shop/early shop/late shop/shopback
FLOOR_ROUTES += enemies/impact enemies/bodies enemies/wound enemies/suppress enemies/pursuit enemies/pass
.PHONY: cartridge-probe
cartridge-probe: cartridge
	$(MAKE) BENCHMARK=1 build/gba-bench-cart/main.gba

.PHONY: visibility-sweep
visibility-sweep: $(CANONICAL) build/guard_art.hpp
	$(MAKE) -C tests enemies_visibility.exe
	python3 -m tools.check_visibility --sweep

test-cartridge: cartridge-probe verify-guards
	python3 tools/check_routes.py --target cart $(FLOOR_ROUTES) shop/ai enemies/passai enemies/floorai \
	    enemies/counter-backout enemies/counter-sprint shop/lynch

test-multiboot: multiboot verify-resident
	$(MAKE) LONGPLAY=1 CART=0 AUDIO=0 LIGHTING=exposure BENCHMARK=1 build/gba-bench-longplay/main.gba
	python3 tools/check_routes.py --target longplay $(FLOOR_ROUTES)

test-parity: cartridge multiboot
	python3 tools/verify_status.py --report build/parity.json main.gba build/gba-silent-longplay/main.gba $(FLOOR_ROUTES)

# Capture the actual release ROM with mGBA. Never substitute a host sampler.
ROUTE ?= shop/clear
preview: $(if $(filter multiboot,$(PROFILE)),multiboot,cartridge)
	$(if $(filter cartridge multiboot,$(PROFILE)),,$(error PROFILE must be cartridge or multiboot))
	python3 tools/capture_route.py tests/routes/$(ROUTE).json $(if $(filter multiboot,$(PROFILE)),build/gba-silent-longplay/main.gba,main.gba) build/preview/$(PROFILE)/$(ROUTE)

# The DVD slice has its own asset layout, linker audit and source branch.
# Stage a clean snapshot without switching branches or touching main.gba.
POCKET_REF ?= ab245ce94800a195eb382cd2f47addb11f873351
POCKET_BUILD = build/pocket-target/$(shell git rev-parse --verify "$(POCKET_REF)^{commit}")
.PHONY: pocket pocket-test
pocket:
	@git cat-file -e "$(POCKET_REF)^{commit}" 2>/dev/null || { echo "Fetch codex/pocket or set POCKET_REF to a Pocket commit."; exit 1; }
	mkdir -p $(POCKET_BUILD)
	git archive --output=$(POCKET_BUILD)/source.tar "$(POCKET_REF)"
	mkdir -p $(POCKET_BUILD)/src
	tar -xf $(POCKET_BUILD)/source.tar -C $(POCKET_BUILD)/src
	cd $(POCKET_BUILD)/src && python3 -m tools.pocket
	$(MAKE) -C $(POCKET_BUILD)/src POCKET=1 AUDIO=0 CART=0 main.gba check-gba-link
	cp $(POCKET_BUILD)/src/main.gba build/pocket.gba

pocket-test: pocket
	cd $(POCKET_BUILD)/src && python3 trials/pocket/verify.py
	$(MAKE) -C $(POCKET_BUILD)/src POCKET=1 AUDIO=0 CART=0 BENCHMARK=1 build/gba-bench-pocket/main.gba
	cd $(POCKET_BUILD)/src && python3 "$(abspath tools/check_routes.py)" pocket/route pocket/recovery --target pocket

# Preserve the playable street, car cover and earlier renderer together.
# Pin the original sources so rebuilding them never overwrites Last Copy.
LAST_COPY_REF := 0710fbbd3c823dde564db249ca6da514ba657715
LAST_COPY_DIR := build/last-copy
.PHONY: last-copy last-copy-cars
$(LAST_COPY_DIR)/.source-$(LAST_COPY_REF):
	mkdir -p $(LAST_COPY_DIR)
	git archive --output=$(LAST_COPY_DIR)/source.tar $(LAST_COPY_REF)
	tar -xf $(LAST_COPY_DIR)/source.tar -C $(LAST_COPY_DIR)
	touch $@

last-copy: $(LAST_COPY_DIR)/.source-$(LAST_COPY_REF)
	$(MAKE) -C $(LAST_COPY_DIR) cartridge
	$(MAKE) -C $(LAST_COPY_DIR) multiboot

last-copy-cars: last-copy
	$(MAKE) -C $(LAST_COPY_DIR) BENCHMARK=1 build/gba-bench-cart/main.gba
	cp .omp/skills/mgba-development/project.json $(LAST_COPY_DIR)/.omp/skills/mgba-development/
	cd $(LAST_COPY_DIR) && python3 tools/check_routes.py --target cart streets/row streets/park streets/front streets/east

.PHONY: team-test team-mgba
team-test: $(CANONICAL)
	$(MAKE) -C tests sales_floor.exe
	tests/sales_floor.exe
	python3 -m unittest tools.test_sales_floor tools.test_coop

team-mgba: cartridge-probe
	python3 -m tools.team.coop all --capture
	python3 -m tools.team.coop all --approach --capture
	python3 -m tools.team.coop all --original

check: guard-test
	python3 -m unittest tools.test_compile_map tools.test_assets tools.test_catalog tools.test_profiles tools.test_audio_budget tools.test_sales_floor tools.test_coop
	$(MAKE) -C tests check
	tests/renderer_tests.exe illustrations
	python3 -m tools.verify_character_art

viewer:
	cd tools/bsp-viewer && bun run build
viewer-test:
	cd tools/bsp-viewer && bun run test

clean:
	$(MAKE) -C tests clean
	rm -rf build/gba* build/sdl build/longplay build/exposure build/longplay.gba build/guard_art.hpp
	rm -f $(ROMNAME).elf $(ROMNAME).gba $(ROMNAME).map $(ROMNAME)-sdl.exe

.PHONY: sprite-probe pixel-probe
sprite-probe: PROBE = tools/probe_portal_coverage.cpp
pixel-probe: PROBE = tools/probe_pixels.cpp game/render/SoftwareRenderer.cpp
sprite-probe pixel-probe:
	@g++ $(CXXFLAGS) -DSYS_SDL -DRENDER_BENCHMARK -USHOP_GAME $(PROBE_FLAGS) \
		$(PROBE) $(CORE) -o tests/$@.exe
	@./tests/$@.exe

# Preview a generated profile without replacing the project's generated headers.
BLENDER ?= blender
# The game builds from the checked-in indexed atlas without Blender.
RUNNER_BLENDER = ALSOFT_DRIVERS=null SDL_AUDIODRIVER=dummy $(BLENDER) -b --factory-startup -t 8
RUNNER_EXPORT = --python-exit-code 1 -P tools/runner/rig.py
.PHONY: runner-rig runner-bake runner-stride runner-motion runner-incline
runner-rig:
	$(RUNNER_BLENDER) $(RUNNER_EXPORT)

runner-bake:
	$(RUNNER_BLENDER) $(if $(RUNNER_SCENE),"$(RUNNER_SCENE)") $(RUNNER_EXPORT) -- $(if $(RUNNER_SCENE),--edited) --render
	python3 tools/runner/bake.py
	$(MAKE) runner-stride

runner-stride:
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/sprint.py
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/crouch.py
	python3 tools/runner/stride.py
	$(MAKE) runner-motion
	$(MAKE) runner-incline

runner-incline:
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/incline.py
	python3 tools/runner/incline_bake.py

runner-motion:
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/vault.py
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/sidestep.py
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/recovery.py
	$(RUNNER_BLENDER) --python-exit-code 1 -P tools/runner/crawl.py
	python3 tools/runner/motion.py
	$(MAKE) generate

.PHONY: stage-worker stage-designer stage-test
stage-worker:
	@test -f "$(STAGE)/game/generated/profile.gen.hpp"
	g++ -I"$(STAGE)" $(CXXFLAGS) $(if $(STAGE_CAMERA),-DSTAGE_CAMERA,-USHOP_GAME) -O1 -g0 tools/stage_designer/worker.cpp tools/bsp-viewer/viewer_core.cpp \
		$(CORE) game/render/SoftwareRenderer.cpp $(if $(STAGE_CAMERA),system/Hud.cpp) -o "$(STAGE)/preview"

stage-designer:
	$(BLENDER) --factory-startup --python tools/stage_designer/start.py $(if $(STAGE_MAP),-- "$(STAGE_MAP)")

stage-test:
	ALSOFT_DRIVERS=null SDL_AUDIODRIVER=dummy $(BLENDER) -b --factory-startup --python-exit-code 1 --python tests/stage_designer.py

.PHONY: shop-mgba
shop-mgba: test-cartridge team-mgba

.PHONY: play play-test
play:
	mkdir -p build/shop
	emcc -std=c++17 -O3 -I. -DSHOP_GAME -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		tools/play/host.cpp $(CORE) game/render/SoftwareRenderer.cpp system/Hud.cpp \
		-sSTANDALONE_WASM --no-entry -Wl,--export=preview -Wl,--export=restart -Wl,--export=advance \
		-Wl,--export=paint -Wl,--export=readStatus -Wl,--export=readRoom \
		-Wl,--export=readTurn -Wl,--export=readBearing -Wl,--export-memory -o build/shop/shop.wasm
	python3 tools/play/pack.py

play-test: play
	env node tools/play/market.mjs

.PHONY: character-test
character-test: guard-test
	python3 -m unittest tools.test_character_pipeline tools.test_runner_longplay

.PHONY: guard-test verify-guards verify-resident
guard-test: $(CANONICAL) $(LONGPLAY_ASSETS) build/guard_art.hpp
	python3 -m unittest tools.test_guard_art

verify-guards: cartridge
	python3 -m tools.verify_guards

verify-resident: multiboot
	python3 -m tools.verify_resident
