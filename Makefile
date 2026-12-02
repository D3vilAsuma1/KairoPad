CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude

BUILD_DIR := build
MAPPER_TEST := $(BUILD_DIR)/test_mapper

.PHONY: all test clean

all: test

$(BUILD_DIR):
	mkdir -p $@

$(MAPPER_TEST): src/core/mapper.c tests/test_mapper.c include/kairopad/mapper.h include/kairopad/input.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/core/mapper.c tests/test_mapper.c -o $@

test: $(MAPPER_TEST)
	./$(MAPPER_TEST)

clean:
	rm -rf $(BUILD_DIR)
