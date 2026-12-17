CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2 -Iinclude
SAN_CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

CORE_SRCS = src/editor_core.c src/syntax.c src/term.c
BIN_SRCS = $(CORE_SRCS) src/main.c
TEST_SRCS = $(CORE_SRCS) tests/test_main.c

.PHONY: all test sanitize clean

all: build/c_kilo

build/c_kilo: $(BIN_SRCS) include/editor.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(BIN_SRCS) -o build/c_kilo

test: $(TEST_SRCS) include/editor.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(TEST_SRCS) -o build/test_kilo
	./build/test_kilo

sanitize: $(TEST_SRCS) include/editor.h
	@mkdir -p build
	$(CC) $(SAN_CFLAGS) $(TEST_SRCS) -o build/test_kilo_san
	./build/test_kilo_san

clean:
	rm -rf build *.o *.dSYM
