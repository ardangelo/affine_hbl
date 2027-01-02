# Canonical assets include the shared map, collision, actor states and viewer data.
# Alternate layouts shadow only the three headers that vary between targets.
ART := gfx/lava-castle
# The full pose library is composed once, before either profile selects poses.
COSTUME := $(foreach group,kit shelter traverse,$(foreach gun,1 2 3 4,$(group)$(gun).png))
CHARACTER_FILES := contacts.json environment.json $(COSTUME) $(addprefix kane/,$(COSTUME))
CHARACTER_SOURCES := $(addprefix $(ART)/characters/,$(CHARACTER_FILES))
CHARACTER_ART := $(addprefix build/characters/,$(CHARACTER_FILES))
CHARACTER_TOOLS := tools/character_art.py tools/character_reduce.cpp
$(CHARACTER_ART) &: $(CHARACTER_SOURCES) $(CHARACTER_TOOLS)
	python3 -m tools.character_art

# The streamed and resident guard selectors read the same indexed masters.
# None of these four files contributes to the canonical map or runner bank.
GUARD_SHEETS := $(addprefix $(ART)/characters/,combat.png combat.json guards.png guards.json)
GUARD_INPUTS := $(GUARD_SHEETS) $(ART)/actors.png tools/guard_art.py tools/runner_art.py tools/runner_poses.py
ASSET_INPUTS := $(CHARACTER_ART) tools/aim_art.py tools/character_poses.py tools/character_pack.py game/render/Barrels.hpp maps/doorway.json maps/actors.json maps/surfaces.json \
    $(filter-out $(GUARD_SHEETS),$(wildcard $(ART)/*.png $(ART)/*.json $(ART)/*/*.png $(ART)/*/*.json)) \
    assets/catalog.json assets/library/bays.json maps/dressing.json tools/asset_catalog.py \
    $(addprefix tools/,build_assets.py generate_demo_assets.py compile_map.py \
    diagnostics.py camera_path.py render_plan.py visibility.py graph_plan.py portal_views.py runner_art.py runner_team.py runner_poses.py shop_walls.py \
    shopfront.py street_props.py market_art.py street_art.py shop_sky.py \
    shop_materials.py shop_planes_art.py shop_lighting.py side_art.py stonework.py)
BINDINGS := demo_assets.gen.hpp profile.gen.hpp runner_art.gen.hpp
CANONICAL := $(addprefix game/generated/,$(BINDINGS) diagnostics.gen.hpp \
    doorway_map.gen.hpp doorway.json doorway.analysis.json) \
    maps/demo-assets.json maps/demo-atlas.png maps/demo.png maps/demo.pal maps/demo.tsj
EXPOSURE_ASSETS := $(addprefix build/exposure/game/generated/,$(BINDINGS))
LONGPLAY_ASSETS := $(addprefix build/longplay/game/generated/,$(BINDINGS)) build/longplay/guard_art.hpp

generate: $(CANONICAL)
$(CANONICAL) &: $(ASSET_INPUTS) $(if $(filter generate,$(MAKECMDGOALS)),force-assets)
	python3 -m tools.build_assets cartridge
.PHONY: force-assets
$(EXPOSURE_ASSETS) &: $(CANONICAL) $(ASSET_INPUTS)
	python3 -m tools.build_assets exposure
$(LONGPLAY_ASSETS) &: $(CANONICAL) $(ASSET_INPUTS) $(GUARD_INPUTS) tools/longplay.py tools/runner_longplay.py tools/character_selection.py tools/reduction.py assets/profiles/multiboot.json
	python3 -m tools.build_assets multiboot

# Order the first clean build before the compiler has written dependency files.
ifeq ($(strip $(PROFILE_DIR)),)
$(filter-out %.asm.gba.o,$(GBA_OBJS)): | $(CANONICAL)
$(SDL_OBJS) check play viewer viewer-test: | $(CANONICAL)
endif
ifeq ($(LONGPLAY),1)
$(filter-out %.asm.gba.o,$(GBA_OBJS)): $(LONGPLAY_ASSETS)
else ifeq ($(LIGHTING),exposure)
$(filter-out %.asm.gba.o,$(GBA_OBJS)): $(EXPOSURE_ASSETS)
endif

# Spectrum, Exposure and host play share the cartridge stream. Longplay
# generates its selector together with the private boot data above.
build/guard_art.hpp: $(GUARD_INPUTS)
	python3 -m tools.guard_art
generate check team-test play build/sdl/game/shop/Corner.o: build/guard_art.hpp
ifneq ($(strip $(STAGE_CAMERA)),)
stage-worker: build/guard_art.hpp
endif
ifneq ($(LONGPLAY),1)
ifneq ($(strip $(SHOP_GAME)),)
$(GB)/game/shop/Corner.gba.o: build/guard_art.hpp
endif
endif
