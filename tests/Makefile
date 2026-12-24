.PHONY: check clean
BUILD := ../build/tests
CXXFLAGS := -g -O2 -std=c++17 -Wall -Wextra -fsanitize=address -I.. -DSYS_SDL \
	$(shell sdl2-config --cflags)
CORE := $(shell cat ../game/core.sources) game/render/SoftwareRenderer.cpp
PROGRAMS := math_tests.exe register_tests.exe renderer_tests.exe

check: $(PROGRAMS)
	./math_tests.exe
	./register_tests.exe
	./renderer_tests.exe

math_tests.exe: $(BUILD)/tests/math_tests.o $(BUILD)/math/division.iwram.o
register_tests.exe: $(BUILD)/tests/register_tests.o
renderer_tests.exe: $(BUILD)/tests/renderer_tests.o $(CORE:%.cpp=$(BUILD)/%.o)
$(PROGRAMS):
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/%.o: ../%.cpp Makefile ../game/core.sources
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(CORE:%.cpp=$(BUILD)/%.d) $(PROGRAMS:%.exe=$(BUILD)/tests/%.d)

clean:
	rm -rf $(BUILD)
	rm -f $(PROGRAMS) sprite-probe.exe pixel-probe.exe
