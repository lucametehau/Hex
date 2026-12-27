VERSION=1.7
CXXFLAGS ?= -O3 -std=c++20

.PHONY: all datagen shuffle test_network

all:
	$(CXX) $(CXXFLAGS) -DHEX_VERSION='"$(VERSION)"' src/*.cpp src/search/*.cpp src/uhi/*.cpp -o hex-$(VERSION)

datagen:
	$(CXX) $(CXXFLAGS) -pthread src/datagen/main.cpp src/search/*.cpp -o hex-datagen

shuffle:
	$(CXX) $(CXXFLAGS) src/datagen/shuffle.cpp -o shuffle

test_network:
	$(CXX) $(CXXFLAGS) src/datagen/test_network.cpp -o test_network
