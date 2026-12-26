# Run from the repository root with make -f trials/tactics/Makefile.
OUT := build/tactics
SOURCES := $(shell cat game/core.sources) game/render/SoftwareRenderer.cpp system/Hud.cpp trials/tactics/replay.cpp
OBJS := $(SOURCES:%.cpp=$(OUT)/%.o)
$(OUT)/replay: $(OBJS)
	$(CXX) $^ -o $@
$(OUT)/%.o: %.cpp game/core.sources
	@mkdir -p $(@D)
	$(CXX) -I. -DSYS_SDL -DSHOP_GAME -std=c++17 -O2 -Wall -Wextra -MMD -MP -c $< -o $@
-include $(OBJS:.o=.d)
$(OUT)/renderer: $(filter-out $(OUT)/trials/tactics/replay.o,$(OBJS)) $(OUT)/tests/renderer_tests.o
	$(CXX) $^ -o $@
-include $(OUT)/tests/renderer_tests.d
