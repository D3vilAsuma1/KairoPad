CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude

BUILD_DIR := build
MAPPER_TEST := $(BUILD_DIR)/test_mapper
MAPPER_SOURCES := src/core/mapper.c src/profiles/warzone_qwertz.c
MAPPER_HEADERS := include/kairopad/input.h include/kairopad/mapper.h include/kairopad/profiles.h

.PHONY: all test clean

all: test

$(BUILD_DIR):
	mkdir -p $@

$(MAPPER_TEST): $(MAPPER_SOURCES) tests/test_mapper.c $(MAPPER_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(MAPPER_SOURCES) tests/test_mapper.c -o $@

test: $(MAPPER_TEST)
	./$(MAPPER_TEST)

clean:
	rm -rf $(BUILD_DIR)
