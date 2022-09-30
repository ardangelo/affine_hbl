.PHONY = check clean

check: math_tests.exe
	./math_tests.exe

SRC = ..

CXX = g++
AR = ar
CFLAGS = -g -O2
CXXFLAGS = $(CFLAGS) -std=c++17 -Wunused -fsanitize=address \
	-I$(SRC) -DENABLE_FLOAT

# Build rapidcheck

RAPIDCHECK = $(SRC)/rapidcheck
RAPIDCHECK_CFLAGS = -I$(RAPIDCHECK)/include
RAPIDCHECK_SOURCES = $(shell grep '^[ \t]*src/.*\.cpp$$' $(RAPIDCHECK)/CMakeLists.txt)
RAPIDCHECK_SOURCES := $(RAPIDCHECK_SOURCES:%.cpp=$(RAPIDCHECK)/%.cpp)
RAPIDCHECK_OBJS = $(RAPIDCHECK_SOURCES:%.cpp=%.o)

$(RAPIDCHECK)/%.o: $(RAPIDCHECK)/%.cpp
	$(CXX) $(CXXFLAGS) $(RAPIDCHECK_CFLAGS) -c $< -o $@

rapidcheck.a: $(RAPIDCHECK_OBJS)
	$(AR) rcs $@ $(RAPIDCHECK_OBJS)

# Build tests

MATH_HEADERS = $(SRC)/math/math.hpp $(SRC)/math/Fp.hpp $(SRC)/math/Angle.hpp \
	$(SRC)/math/trig.hpp
MATH_OBJS = $(SRC)/math/division.iwram.test.o $(SRC)/math/trig.iwram.test.o

%.test.o: %.cpp $(MATH_HEADERS)
	$(CXX) $(CXXFLAGS) $(RAPIDCHECK_CFLAGS) -c $< -o $@

math_tests.exe: math_tests.test.o rapidcheck.a $(MATH_OBJS)
	$(CXX) $(CXXFLAGS) math_tests.test.o rapidcheck.a $(MATH_OBJS) -o $@

clean:
	rm -f *.o $(RAPIDCHECK_OBJS) math_tests rapidcheck.a
