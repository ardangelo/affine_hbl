.PHONY: check clean

SRC := ..
CXX := g++
CXXFLAGS := -g -O2 -std=c++17 -Wall -Wextra -fsanitize=address -I$(SRC) -DSYS_SDL \
	$(shell sdl2-config --cflags)

check: math_tests.exe register_tests.exe renderer_tests.exe
	./math_tests.exe
	./register_tests.exe
	./renderer_tests.exe

math_tests.exe: math_tests.cpp $(SRC)/math/division.iwram.cpp \
	$(SRC)/math/Fp.hpp $(SRC)/math/Angle.hpp $(SRC)/math/division.hpp $(SRC)/math/trig.hpp
	$(CXX) $(CXXFLAGS) math_tests.cpp $(SRC)/math/division.iwram.cpp -o $@

register_tests.exe: register_tests.cpp $(SRC)/register.hpp $(SRC)/math/Fp.hpp
	$(CXX) $(CXXFLAGS) register_tests.cpp -o $@

renderer_tests.exe: renderer_tests.cpp $(SRC)/game/World.cpp $(SRC)/game/World.iwram.cpp \
	$(SRC)/game/BSP.iwram.cpp $(SRC)/game/Sprites.cpp $(SRC)/game/SideWalls.cpp $(SRC)/game/Portal.cpp \
	$(SRC)/game/SoftwareRenderer.cpp $(SRC)/math/division.iwram.cpp \
	$(SRC)/system/Optimize.hpp $(SRC)/system/ActorTiles.hpp $(SRC)/game/Sprites.hpp $(SRC)/game/SoftwareRenderer.hpp $(SRC)/game/Lighting.hpp $(SRC)/game/VistaPalette.hpp $(SRC)/game/TileStream.hpp $(SRC)/game/SurfaceTextures.hpp \
	$(SRC)/game/generated/doorway_map.gen.hpp $(SRC)/game/generated/demo_assets.gen.hpp
	$(CXX) $(CXXFLAGS) renderer_tests.cpp $(SRC)/game/World.cpp \
		$(SRC)/game/World.iwram.cpp $(SRC)/game/BSP.iwram.cpp \
		$(SRC)/game/Sprites.cpp $(SRC)/game/SideWalls.cpp $(SRC)/game/Portal.cpp $(SRC)/game/SoftwareRenderer.cpp \
		$(SRC)/math/division.iwram.cpp -o $@

clean:
	rm -f math_tests.exe register_tests.exe renderer_tests.exe sprite_probe.exe
