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

# Random inputs checked against the layout invariants, with the sanitizers on.
harf_fuzz: $(SRC) tests/fuzz_layout.c
	$(CC) -std=c99 -g -fsanitize=address,undefined -Isrc -o $@ $(SRC) tests/fuzz_layout.c

fuzz: harf_fuzz
	./harf_fuzz

clean:
	rm -f harf_tests harf_demo harf_fuzz

.PHONY: all test fuzz clean
