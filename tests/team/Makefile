# Run at the repository root. Native tests share the production core.
OUT := build/team
CXXFLAGS := -std=c++17 -O1 -I. -DSYS_SDL -DSHOP_GAME -Wall -Wextra
CORE := $(shell cat game/core.sources) game/render/SoftwareRenderer.cpp system/Hud.cpp
SHARED := $(CORE:%.cpp=$(OUT)/%.o)
TESTS := ai switch coop art
BINS := $(addprefix $(OUT)/,$(TESTS))

.PHONY: all
all: $(BINS)

$(BINS): $(OUT)/%: $(OUT)/tests/team/%.o $(SHARED)
	$(CXX) $^ -o $@

$(OUT)/%.o: %.cpp tests/team/Makefile game/core.sources
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(SHARED:.o=.d) $(addprefix $(OUT)/tests/team/,$(addsuffix .d,$(TESTS)))
