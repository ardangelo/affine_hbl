.PHONY: check clean
BUILD := ../build/tests
CXXFLAGS := -g -O2 -std=c++17 -Wall -Wextra -fsanitize=address -I.. -DSYS_SDL -DSHOP_GAME \
	$(shell sdl2-config --cflags)
CORE := $(shell cat ../game/core.sources) game/render/SoftwareRenderer.cpp system/Hud.cpp
PROGRAMS := audio_tests.exe math_tests.exe register_tests.exe renderer_tests.exe sales_floor.exe

check: $(PROGRAMS) castle_tests.exe
	./audio_tests.exe
	./math_tests.exe
	./register_tests.exe
	./castle_tests.exe
	cd .. && mkdir -p build/shop && tests/renderer_tests.exe
	cd .. && tests/sales_floor.exe

audio_tests.exe: $(BUILD)/tests/audio_tests.o $(BUILD)/tests/Listener.o
$(BUILD)/tests/audio_tests.o: CXXFLAGS += -DSHOP_AUDIO
$(BUILD)/tests/Listener.o: ../game/audio/Listener.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -DSHOP_AUDIO -MMD -MP -c $< -o $@
-include $(BUILD)/tests/Listener.d

math_tests.exe: $(BUILD)/tests/math_tests.o $(BUILD)/math/division.iwram.o
register_tests.exe: $(BUILD)/tests/register_tests.o
renderer_tests.exe sales_floor.exe: %.exe: $(BUILD)/tests/%.o $(CORE:%.cpp=$(BUILD)/%.o)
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
