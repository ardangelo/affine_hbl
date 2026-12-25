# Use from the root. No product sources, generated assets or public ROMs change.
override CONFIG := audio/base
include Makefile
VARIANT_1 := vox
VARIANT_2 := speech
VARIANT_3 := sunny
OUT := build/audio/$(or $(VARIANT_$(VOX)),radio)
ifneq ($(filter 1 2 3,$(VOX)),)
VOICE := -DPEARL_VOX $(if $(filter 2 3,$(VOX)),-DPEARL_SPEECH)
GENERATOR := trials.radio.vox.bank
else
GENERATOR := trials.radio.score
endif
DIR := trials/radio
OBJ := $(subst $(GB)/main.gba.o,$(OUT)/main.gba.o,$(GBA_OBJS))
OBJ := $(subst $(GB)/system/Video.iwram.gba.o,$(OUT)/Video.iwram.gba.o,$(OBJ)) $(OUT)/Player.gba.o
OBJ := $(subst $(GB)/game/render/Turn.iwram.gba.o,$(OUT)/Turn.iwram.gba.o,$(OBJ))
.DEFAULT_GOAL := radio
.PHONY: radio
radio: $(GB)/main.gba $(OUT)/main.gba
	python3 -m trials.radio.audit $(notdir $(OUT))
$(OUT)/bank.hpp: $(DIR)/score.py $(if $(VOICE),$(DIR)/vox/bank.py) $(if $(filter 2 3,$(VOX)),$(DIR)/vox/guards.pcm) $(if $(filter 3,$(VOX)),$(DIR)/vox/sunny.json)
	@mkdir -p $(@D)
	python3 -m $(GENERATOR) $(@D)
$(OUT)/main.cpp: main.cpp $(DIR)/Makefile
	@mkdir -p $(@D)
	sed -e '/^int main()/i #include "trials/radio/Cues.hpp"' -e '/game.Simulate();/a\        listen(game);' $< > $@
$(OUT)/Video.iwram.cpp: system/Video.iwram.cpp $(DIR)/Makefile
	@mkdir -p $(@D)
	sed -e '/^#include "system\/Optimize.hpp"/a namespace pearl { void tick(); void refill(); }' \
	    -e '/++refreshCount;/a\    pearl::tick();' \
	    -e '/irqInit();/a\    irqSet(IRQ_TIMER1, pearl::refill); irqEnable(IRQ_TIMER1);' $< > $@
$(OUT)/main.gba.o: $(OUT)/main.cpp $(DIR)/Cues.hpp
	arm-none-eabi-g++ $(CXXFLAGS) $(VOICE) $(GBA_CXXFLAGS) $(GBA_RARCH) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(OUT)/Player.gba.o: $(DIR)/Player.cpp $(OUT)/bank.hpp $(DIR)/Player.hpp $(DIR)/Makefile
	arm-none-eabi-g++ $(CXXFLAGS) $(VOICE) -I$(OUT) -Os $(GBA_CXXFLAGS) $(GBA_RARCH) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(OUT)/Video.iwram.gba.o: $(OUT)/Video.iwram.cpp
	arm-none-eabi-g++ $(CXXFLAGS) $(VOICE) -I$(OUT) -Isystem -Os $(GBA_CXXFLAGS) $(GBA_IARCH) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(OUT)/main.elf: $(OBJ)
	arm-none-eabi-g++ $^ $(GBA_RARCH) $(subst $(GB)/main.map,$(OUT)/main.map,$(GBA_LDFLAGS)) -o $@
$(OUT)/main.gba: $(OUT)/main.elf
	arm-none-eabi-objcopy -O binary $< $@
	gbafix $@ -tPEARL
	python3 -c "from pathlib import Path; p=Path('$@'); p.open('ab').write(bytes(-p.stat().st_size % 16))"
-include $(OUT)/main.gba.d $(OUT)/Video.iwram.gba.d $(OUT)/Player.gba.d

$(OUT)/ElbowRaster.hpp: game/render/ElbowRaster.hpp $(DIR)/shelf.py tools/shopfront.py tools/shop_walls.py game/generated/demo_assets.gen.hpp
	@mkdir -p $(@D)
	python3 -m trials.radio.shelf $(OUT)
$(OUT)/Turn.iwram.cpp: game/render/Turn.iwram.cpp $(DIR)/Makefile
	@mkdir -p $(@D)
	cp $< $@
$(OUT)/Turn.iwram.gba.o: $(OUT)/Turn.iwram.cpp $(OUT)/ElbowRaster.hpp
	arm-none-eabi-g++ $(CXXFLAGS) -Igame/render $(GBA_CXXFLAGS) $(GBA_IARCH) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
-include $(OUT)/Turn.iwram.gba.d
