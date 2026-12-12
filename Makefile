# Plain make build for people who do not want CMake.
CC ?= cc
CFLAGS ?= -std=c99 -Os -Wall -Wextra -Wpedantic -Werror -Isrc
SRC = src/harf.c src/harf_tables.c

all: harf_tests harf_demo

harf_tests: $(SRC) tests/run_tests.c
	$(CC) $(CFLAGS) -o $@ $(SRC) tests/run_tests.c

harf_demo: $(SRC) examples/demo.c
	$(CC) $(CFLAGS) -o $@ $(SRC) examples/demo.c

test: harf_tests
	./harf_tests tests/corpus

clean:
	rm -f harf_tests harf_demo

.PHONY: all test clean
