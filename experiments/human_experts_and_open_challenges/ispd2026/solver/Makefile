CXX ?= g++
ARCH ?= -march=x86-64-v3
CXXFLAGS ?= -std=c++20 -O3 -fopenmp -Wall -Wextra -Wno-missing-field-initializers -ffp-contract=fast $(ARCH)
opt: main.cpp $(wildcard *.h)
	$(CXX) $(CXXFLAGS) -o opt.$$$$.tmp main.cpp && mv -f opt.$$$$.tmp opt
