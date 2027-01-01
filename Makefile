VERSION=1.10
BOARD_SIZE ?= 13

all:
	g++ -O3 -std=c++20 -DHEX_BOARD_SIZE=$(BOARD_SIZE) src/*.cpp src/search/*.cpp src/uhi/*.cpp -o hex-$(VERSION)

.PHONY: datagen
datagen:
	g++ -O3 -std=c++20 -pthread -DHEX_BOARD_SIZE=$(BOARD_SIZE) src/datagen/main.cpp src/search/search.cpp -o hex-datagen

.PHONY: shuffle
shuffle:
	g++ -O3 -std=c++20 src/datagen/shuffle.cpp -o shuffle

.PHONY: gui
gui:
	python3 gui/server.py --open --port 0
