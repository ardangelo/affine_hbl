.PHONY: check clean
BUILD := ../build/tests
CXXFLAGS := -g -O2 -std=c++17 -Wall -Wextra -fsanitize=address -I.. -DSYS_SDL -DSHOP_GAME \
	$(shell sdl2-config --cflags)
CORE := $(shell cat ../game/core.sources) game/render/SoftwareRenderer.cpp system/Hud.cpp
ENEMY_TESTS := enemies_combat.exe enemies_stream.exe enemies_motion.exe enemies_accuracy.exe enemies_pressure.exe enemies_tactics.exe
PROGRAMS := enemies_visibility.exe $(ENEMY_TESTS) audio_tests.exe math_tests.exe register_tests.exe renderer_tests.exe sales_floor.exe actor_tests.exe surface_tests.exe

check: $(PROGRAMS) castle_tests.exe
	./audio_tests.exe
	./math_tests.exe
	./register_tests.exe
	./actor_tests.exe
	./surface_tests.exe
	./enemies_combat.exe
	./enemies_stream.exe
	./enemies_motion.exe
	./enemies_accuracy.exe
	./enemies_pressure.exe
	./enemies_tactics.exe
	cd .. && python3 -m tools.check_visibility
	./castle_tests.exe
	cd .. && mkdir -p build/shop && tests/renderer_tests.exe
	cd .. && tests/sales_floor.exe

.PHONY: surface-sweep
surface-sweep: surface_tests.exe
	./surface_tests.exe --sweep

audio_tests.exe: $(BUILD)/tests/audio_tests.o $(BUILD)/tests/Listener.o
$(BUILD)/tests/audio_tests.o: CXXFLAGS += -DSHOP_AUDIO
$(BUILD)/tests/Listener.o: ../game/audio/Listener.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -DSHOP_AUDIO -MMD -MP -c $< -o $@
-include $(BUILD)/tests/Listener.d

math_tests.exe: $(BUILD)/tests/math_tests.o $(BUILD)/math/division.iwram.o
register_tests.exe: $(BUILD)/tests/register_tests.o
.PHONY: enemies
enemies: $(ENEMY_TESTS) sales_floor.exe enemies_visibility.exe
	./enemies_combat.exe
	./enemies_stream.exe
	./enemies_motion.exe
	./enemies_accuracy.exe
	./enemies_pressure.exe
	./enemies_tactics.exe
	cd .. && python3 -m tools.check_visibility
	cd .. && tests/sales_floor.exe

# Direct make -C tests invocations also need the cartridge selector before
# the first compile, when the compiler has not emitted its dependencies.
.PHONY: force-guard-check
../build/guard_art.hpp: force-guard-check
	$(MAKE) -C .. build/guard_art.hpp
$(BUILD)/game/shop/Corner.o $(BUILD)/tests/enemies_stream.o $(BUILD)/tests/enemies_motion.o: ../build/guard_art.hpp

$(BUILD)/tests/enemies_visibility.o $(BUILD)/game/shop/Corner.o \
$(BUILD)/game/render/Contacts.o $(BUILD)/game/render/Sprites.o: CXXFLAGS += -DSHOP_VISIBILITY_TRACE

# The actor test includes Sprites.cpp to exercise the private admission ledger.
actor_tests.exe: $(BUILD)/tests/actor_tests.o $(filter-out $(BUILD)/game/render/Sprites.o,$(CORE:%.cpp=$(BUILD)/%.o))
$(BUILD)/tests/actor_tests.o: CXXFLAGS += -fsanitize=undefined -fno-sanitize-recover=undefined -fno-strict-aliasing
actor_tests.exe: private CXXFLAGS += -fsanitize=undefined

enemies_visibility.exe $(ENEMY_TESTS) renderer_tests.exe sales_floor.exe surface_tests.exe: %.exe: $(BUILD)/tests/%.o $(CORE:%.cpp=$(BUILD)/%.o)
$(PROGRAMS):
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/%.o: ../%.cpp Makefile ../game/core.sources
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(CORE:%.cpp=$(BUILD)/%.d) $(PROGRAMS:%.exe=$(BUILD)/tests/%.d)

clean:
	rm -rf $(BUILD)
	rm -f $(PROGRAMS) castle_tests.exe sprite-probe.exe pixel-probe.exe

.PHONY: castle-profile
castle-profile:
	cd .. && python3 -m tools.castle_fixture

castle_tests.exe: castle-profile
	$(CXX) -I$(BUILD)/castle $(CXXFLAGS) -USHOP_GAME castle_tests.cpp \
		$(addprefix ../,$(filter-out system/Hud.cpp,$(CORE))) -o $@
