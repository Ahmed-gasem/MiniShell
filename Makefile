# make          build the shell  -> build/minishell
# make run      shell in the terminal
# make gui      the window (builds first)
# make test     quick checks
# make clean

CC      = cc
CFLAGS  = -Wall -Wextra -std=gnu11 -O2
SRC     = $(wildcard src/*.c)
OBJ     = $(SRC:src/%.c=build/%.o)
BIN     = build/minishell
PYTHON ?= python3

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

build/%.o: src/%.c src/*.h | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

run: $(BIN)
	./$(BIN)

gui: $(BIN)
	$(PYTHON) gui/main.py

test: $(BIN)
	sh tests/run_tests.sh

clean:
	rm -rf build

.PHONY: run gui test clean
