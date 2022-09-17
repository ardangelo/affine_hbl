.PHONY = check clean

check: math_tests
	./math_tests

CXX = g++
AR = ar
CFLAGS = -g -O2
CXXFLAGS = $(CFLAGS) -std=c++17 -Wunused -fsanitize=address -DENABLE_FLOAT

MATH_OBJS = division.test.o

RAPIDCHECK = ../rapidcheck
RAPIDCHECK_CFLAGS = -I$(RAPIDCHECK)/include
RAPIDCHECK_SOURCES = $(shell grep '^[ \t]*src/.*\.cpp$$' $(RAPIDCHECK)/CMakeLists.txt)
RAPIDCHECK_SOURCES := $(RAPIDCHECK_SOURCES:%.cpp=$(RAPIDCHECK)/%.cpp)
RAPIDCHECK_OBJS = $(RAPIDCHECK_SOURCES:%.cpp=%.o)

%.test.o: %.cpp
	$(CXX) $(CXXFLAGS) $(RAPIDCHECK_CFLAGS) -c $< -o $@

$(RAPIDCHECK)/%.o: $(RAPIDCHECK)/%.cpp
	$(CXX) $(CXXFLAGS) $(RAPIDCHECK_CFLAGS) -c $< -o $@

rapidcheck.a: $(RAPIDCHECK_OBJS)
	$(AR) rcs $@ $(RAPIDCHECK_OBJS)

math_tests: math_tests.test.o rapidcheck.a $(MATH_OBJS)
	$(CXX) $(CXXFLAGS) math_tests.test.o rapidcheck.a $(MATH_OBJS) -o $@

clean:
	rm -f *.o $(RAPIDCHECK_OBJS) math_tests rapidcheck.a