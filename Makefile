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


# PS4-only compile check for the first native input backend.
# This intentionally creates an object only: no PRX, payload, or PKG.
PS4_TOOLCHAIN ?= /home/asuma/ps4dev/OpenOrbis/PS4Toolchain
GOLDHEN_SDK ?= /home/asuma/ps4dev/GoldHEN_Plugins_SDK
PS4_CC ?= clang
PS4_BUILD_DIR := build/ps4
PS4_INPUT_OBJ := $(PS4_BUILD_DIR)/input_backend.o

.PHONY: ps4-input-check ps4-input-clean

$(PS4_BUILD_DIR):
	mkdir -p $@

$(PS4_INPUT_OBJ): src/platform/ps4/input_backend.c include/kairopad/platform/ps4/input_backend.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	@test -f "$(PS4_TOOLCHAIN)/include/orbis/libkernel.h" || (echo "Missing OpenOrbis libkernel.h"; exit 1)
	@test -f "$(GOLDHEN_SDK)/include/Common.h" || (echo "Missing GoldHEN Common.h"; exit 1)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -I"$(GOLDHEN_SDK)/include" -Iinclude -o "$@" "$<"

ps4-input-check: $(PS4_INPUT_OBJ)
	@echo "KairoPad PS4 input backend compile check passed (object only; not linked)."

ps4-input-clean:
	rm -f "$(PS4_INPUT_OBJ)"
