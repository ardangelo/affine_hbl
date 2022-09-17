ROMNAME	= main

TARGETS = $(ROMNAME)-sdl.exe

# Detect devkitPro support
ifneq (,$(wildcard $(DEVKITARM)/gba_rules))
	# Source GBA Make rules
	PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)
	include $(DEVKITARM)/gba_rules

	# Add GBA target
	TARGETS += $(ROMNAME).gba
endif

# Set SDL package location for macOS / Windows
#PACKAGES = /opt/local
#PACKAGES = /mingw64
PACKAGES = /usr

# Detect SDL support, add SDL target
ifneq (,$(wildcard $(PACKAGES)/bin/sdl2-config))
	TARGETS += $(ROMNAME)-sdl.exe
endif

all: $(TARGETS)

# General C++, LD flags
CXXFLAGS = -I. -std=c++17 -g -O2 -Wall -ffast-math -fconcepts \
	-fno-strict-aliasing -Winvalid-pch
LDFLAGS  = $(CXXFLAGS)

# GBA flags

GBA_SPECS = -specs=gba_mb.specs

GBA_RARCH = -mthumb-interwork -mthumb
GBA_IARCH = -mthumb-interwork -marm -mlong-calls

GBA_CC       = arm-none-eabi-g++
GBA_ASFLAGS  = -mthumb-interwork
GBA_CXXFLAGS = $(TONC_CFLAGS) -mcpu=arm7tdmi -mtune=arm7tdmi \
	-DSYS_GBA -DENABLE_FLOAT \
	-fno-exceptions -fno-non-call-exceptions -fno-rtti -fno-threadsafe-statics
GBA_LDFLAGS	 = $(TONC_LIBS) $(GBA_SPECS) -Wl,-Map,$(ROMNAME).map

# SDL flags

SDL_CC = g++
SDL_CXXFLAGS = $(shell $(PACKAGES)/bin/sdl2-config --cflags) \
	-DSYS_SDL -DENABLE_FLOAT \
	-fsanitize=address
SDL_LDFLAGS  = $(shell $(PACKAGES)/bin/sdl2-config --libs) -fsanitize=address
#SDL_LDFLAGS  = $(shell $(PACKAGES)/bin/sdl2-config --libs) -mconsole

# Math primitives

MATH_HEADERS = math/math.hpp math/Fp.hpp math/Angle.hpp math/trig.hpp
MATH_OBJS = math/division.@.o math/trig.@.o

# Trig lookup tables

TRIG_HEADERS = triglut/Triglut.hpp
TRIG_OBJS = triglut/Triglut.iwram.@.o

triglut/Triglut.hpp: triglut/gen.py triglut/Triglut.incl.hpp
	cp triglut/Triglut.incl.hpp $@
	python3 triglut/gen.py header >> $@

triglut/Triglut.iwram.cpp: triglut/gen.py triglut/Triglut.incl.cpp triglut/Triglut.hpp
	cp triglut/Triglut.incl.cpp $@
	python3 triglut/gen.py source >> $@

# Game sources

SYS_HEADERS  = register.hpp vram.hpp event.hpp $(MATH_HEADERS) $(TRIG_HEADERS)
GAME_HEADERS = \
	game/resources.hpp \
	game/ExampleMap.hpp \
	game/Game.hpp \
	game/World.hpp \
	game/Menu.hpp \
	game/BSP.hpp
ALL_HEADERS = $(SYS_HEADERS) $(GAME_HEADERS)

GBA_HEADERS = $(ALL_HEADERS) system/GBA.hpp
SDL_HEADERS = $(ALL_HEADERS) \
	system/SDL.hpp system/SDL.hpp game/Minimap.hpp

# Game objects

SYS_OBJS = 	$(MATH_OBJS) $(TRIG_OBJS)
GAME_OBJS = \
	main.@.o \
	game/Game.@.o game/Game.iwram.@.o \
	game/World.@.o game/World.iwram.@.o \
	game/Menu.@.o \
	game/BSP.iwram.@.o
ALL_OBJS = $(SYS_OBJS) $(GAME_OBJS)

GBA_OBJS = $(patsubst %.@.o,%.gba.o,$(ALL_OBJS))
SDL_OBJS = $(patsubst %.@.o,%.sdl.o,$(ALL_OBJS)) system/SDL.sdl.o \
	game/Minimap.sdl.o

# GBA targets

%.iwram.gba.o : %.iwram.cpp $(GBA_HEADERS)
	$(GBA_CC) $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_IARCH) -c $< -o $@

%.gba.o : %.cpp $(GBA_HEADERS)
	$(GBA_CC) $(CXXFLAGS) $(GBA_CXXFLAGS) $(GBA_RARCH) -c $< -o $@

# link objects into an elf
$(ROMNAME).elf : $(GBA_OBJS)
	$(GBA_CC) $(GBA_OBJS) $(LDFLAGS) $(GBA_LDFLAGS) -o $(ROMNAME).elf

# objcopy and fix the rom
$(ROMNAME).gba : $(ROMNAME).elf
	arm-none-eabi-objcopy -v -O binary $(ROMNAME).elf $(ROMNAME).gba
	gbafix $(ROMNAME).gba -t$(ROMNAME)

# SDL targets

%.sdl.o: %.cpp $(SDL_HEADERS)
	$(SDL_CC) $(CXXFLAGS) $(SDL_CXXFLAGS) -c $< -o $@

$(ROMNAME)-sdl.exe: $(SDL_OBJS)
	$(SDL_CC) $(SDL_OBJS) $(LDFLAGS) $(SDL_LDFLAGS) -o $(ROMNAME)-sdl.exe

check:
	cd tests && $(MAKE) check

clean:
	cd tests && $(MAKE) clean
	@rm -fv *.gba *.elf *.sav *.map
	@rm -fv *.o triglut/Triglut.iwram.cpp triglut/Triglut.hpp triglut/*.o
	@rm -fv game/*.o system/*.o
	@rm -rfv *.exe *.dSYM
