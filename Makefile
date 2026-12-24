VERSION=1.5-v4

.PHONY: all datagen shuffle test_network

all:
	clang++ -O3 -std=c++20 src/*.cpp src/search/*.cpp src/uhi/*.cpp -o hex-$(VERSION)

datagen:
	clang++ -O3 -std=c++20 src/datagen/main.cpp src/search/*.cpp -o hex-datagen

shuffle:
	clang++ -O3 -std=c++20 src/datagen/shuffle.cpp -o shuffle

test_network:
	clang++ -O3 -std=c++20 src/datagen/test_network.cpp -o test_network
