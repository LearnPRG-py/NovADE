BUILD_DIR := build

.PHONY: all run clean

all:
	cmake -B build
	cmake --build build

format:
	clang-format -i $(shell find . -name '*.cpp' -o -name '*.h')

run: all
	./test
	python sim_grapher.py

clean:
	rm -rf build