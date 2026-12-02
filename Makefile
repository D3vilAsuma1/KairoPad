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
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

ps4-input-check: $(PS4_INPUT_OBJ)
	@echo "KairoPad PS4 input backend compile check passed (object only; not linked)."

ps4-input-clean:
	rm -f "$(PS4_INPUT_OBJ)"

# Standalone GoldHEN input diagnostics PRX.
PS4_LD ?= ld.lld
PS4_CREATE_FSELF ?= /home/asuma/tools/OpenOrbis/OpenOrbis/PS4Toolchain/bin/linux/create-fself

PS4_DIAG_OBJ := $(PS4_BUILD_DIR)/input_diag.o
PS4_CRT_OBJ := $(PS4_BUILD_DIR)/crtprx.o

PS4_INPUTDIAG_ELF := $(PS4_BUILD_DIR)/KairoPad_InputDiag.elf
PS4_INPUTDIAG_OELF := $(PS4_BUILD_DIR)/KairoPad_InputDiag.oelf
PS4_INPUTDIAG_PRX := $(PS4_BUILD_DIR)/KairoPad_InputDiag.prx

.PHONY: ps4-inputdiag ps4-inputdiag-elf ps4-inputdiag-clean

$(PS4_DIAG_OBJ): src/platform/ps4/input_diag.c include/kairopad/platform/ps4/input_backend.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -D__USE_PRINTF__=1 -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_CRT_OBJ): $(GOLDHEN_SDK)/crt/crtprx.c | $(PS4_BUILD_DIR)
	@test -f "$<" || (echo "Missing GoldHEN CRT: $<"; exit 1)
	$(PS4_CC) --target=x86_64-pc-linux-gnu -ffreestanding -nostdlib -fno-builtin -fPIC -mstackrealign -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -c -o "$@" "$<"

$(PS4_INPUTDIAG_ELF): $(PS4_CRT_OBJ) $(PS4_INPUT_OBJ) $(PS4_DIAG_OBJ)
	@test -f "$(PS4_TOOLCHAIN)/link.x" || (echo "Missing OpenOrbis linker script"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libSceLibcInternal.so" || (echo "Missing libSceLibcInternal"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libkernel.so" || (echo "Missing libkernel"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libSceSysmodule.so" || (echo "Missing libSceSysmodule"; exit 1)
	$(PS4_LD) -m elf_x86_64 -pie --export-dynamic --script "$(PS4_TOOLCHAIN)/link.x" -e _init --eh-frame-hdr -L"$(PS4_TOOLCHAIN)/lib" $(PS4_CRT_OBJ) $(PS4_INPUT_OBJ) $(PS4_DIAG_OBJ) -lSceLibcInternal -lkernel -lSceSysmodule -o "$@"

$(PS4_INPUTDIAG_PRX): $(PS4_INPUTDIAG_ELF)
	@test -x "$(PS4_CREATE_FSELF)" || (echo "Missing create-fself: $(PS4_CREATE_FSELF)"; exit 1)
	$(PS4_CREATE_FSELF) -in="$<" -out="$(PS4_INPUTDIAG_OELF)" -lib="$@" --paid 0x3800000000000011

ps4-inputdiag-elf: $(PS4_INPUTDIAG_ELF)
	@echo "KairoPad InputDiag ELF linked."

ps4-inputdiag: $(PS4_INPUTDIAG_PRX)
	@echo "KairoPad InputDiag PRX created: $(PS4_INPUTDIAG_PRX)"

ps4-inputdiag-clean:
	rm -f "$(PS4_DIAG_OBJ)" "$(PS4_CRT_OBJ)" "$(PS4_INPUTDIAG_ELF)" "$(PS4_INPUTDIAG_OELF)" "$(PS4_INPUTDIAG_PRX)"
