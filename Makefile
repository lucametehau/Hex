VERSION=1.10

all:
	g++ -O3 -std=c++20 src/*.cpp src/search/*.cpp src/uhi/*.cpp -o hex-$(VERSION)

.PHONY: gui
gui:
	python3 gui/server.py --open --port 0
