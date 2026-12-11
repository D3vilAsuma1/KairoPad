CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude

BUILD_DIR := build
MAPPER_TEST := $(BUILD_DIR)/test_mapper
LIFECYCLE_TEST := $(BUILD_DIR)/test_lifecycle
IPC_TEST := $(BUILD_DIR)/test_ipc
USER_SELECT_TEST := $(BUILD_DIR)/test_user_select
SAFE_RTLD_BOUNDS_TEST := $(BUILD_DIR)/test_safe_rtld_bounds
MAPPER_SOURCES := src/core/mapper.c src/profiles/warzone_qwertz.c
MAPPER_HEADERS := include/kairopad/input.h include/kairopad/mapper.h include/kairopad/profiles.h
LIFECYCLE_SOURCES := src/core/lifecycle.c
LIFECYCLE_HEADERS := include/kairopad/lifecycle.h
IPC_SOURCES := src/core/ipc.c
IPC_HEADERS := include/kairopad/ipc.h include/kairopad/mapper.h
SAFE_RTLD_BOUNDS_HEADERS := src/platform/ps4/payload/safe_rtld_bounds.h
USER_SELECT_HEADERS := include/kairopad/user_select.h

.PHONY: all test clean

all: test

$(BUILD_DIR):
	mkdir -p $@

$(MAPPER_TEST): $(MAPPER_SOURCES) tests/test_mapper.c $(MAPPER_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(MAPPER_SOURCES) tests/test_mapper.c -o $@

$(LIFECYCLE_TEST): $(LIFECYCLE_SOURCES) tests/test_lifecycle.c $(LIFECYCLE_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LIFECYCLE_SOURCES) tests/test_lifecycle.c -o $@

$(IPC_TEST): $(IPC_SOURCES) tests/test_ipc.c $(IPC_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(IPC_SOURCES) tests/test_ipc.c -o $@

$(SAFE_RTLD_BOUNDS_TEST): tests/test_safe_rtld_bounds.c $(SAFE_RTLD_BOUNDS_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_safe_rtld_bounds.c -o $@

$(USER_SELECT_TEST): tests/test_user_select.c $(USER_SELECT_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_user_select.c -o $@

test: $(MAPPER_TEST) $(LIFECYCLE_TEST) $(IPC_TEST) $(SAFE_RTLD_BOUNDS_TEST) $(USER_SELECT_TEST)
	./$(MAPPER_TEST)
	./$(LIFECYCLE_TEST)
	./$(IPC_TEST)
	./$(SAFE_RTLD_BOUNDS_TEST)
	./$(USER_SELECT_TEST)
	@echo "KairoPad host tests: all tests passed"

clean:
	rm -rf $(BUILD_DIR)

# PS4 development toolchains. SDKs are external and are never vendored here.
PS4_TOOLCHAIN ?= $(HOME)/ps4dev/OpenOrbis/PS4Toolchain
GOLDHEN_SDK ?= $(HOME)/ps4dev/GoldHEN_Plugins_SDK
PS4_CC ?= clang
PS4_LD ?= ld.lld
# GoldHEN Klog configuration for plugin translation units.
PS4_PLUGIN_LOG_FLAGS ?= -D__USE_KLOG__
PS4_PLUGIN_INCLUDE_FLAGS ?= -I"$(GOLDHEN_SDK)/include"
PS4_CREATE_FSELF ?= create-fself
PS4_PAYLOAD_CC ?= clang-21
PS4_PAYLOAD_LD ?= ld.lld-21
PS4_PAYLOAD_SDK ?=
PS4_BUILD_DIR := build/ps4
PS4_INPUT_OBJ := $(PS4_BUILD_DIR)/input_backend.o

.PHONY: ps4-input-check ps4-input-clean

$(PS4_BUILD_DIR):
	mkdir -p $@

$(PS4_INPUT_OBJ): src/platform/ps4/input_backend.c include/kairopad/platform/ps4/input_backend.h include/kairopad/input.h include/kairopad/platform/ps4/log.h Makefile | $(PS4_BUILD_DIR)
	@test -f "$(PS4_TOOLCHAIN)/include/orbis/libkernel.h" || (echo "Missing OpenOrbis libkernel.h"; exit 1)
	@test -f "$(GOLDHEN_SDK)/include/Utilities.h" || (echo "Missing GoldHEN Utilities.h: $(GOLDHEN_SDK)/include/Utilities.h"; exit 1)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE $(PS4_PLUGIN_LOG_FLAGS) $(PS4_PLUGIN_INCLUDE_FLAGS) -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

ps4-input-check: $(PS4_INPUT_OBJ)
	@echo "KairoPad PS4 input backend compile check passed (object only; not linked)."

ps4-input-clean:
	rm -f "$(PS4_INPUT_OBJ)"

# GoldHEN keyboard/mouse-to-mapping bridge PRX. The system payload is separate
# and must be started manually through the GoldHEN Payload Loader.
PS4_DIAG_OBJ := $(PS4_BUILD_DIR)/input_diag.o
PS4_MAPPER_OBJ := $(PS4_BUILD_DIR)/mapper.o
PS4_PROFILE_OBJ := $(PS4_BUILD_DIR)/warzone_qwertz.o
PS4_PROFILE_LOADER_OBJ := $(PS4_BUILD_DIR)/profile_loader.o
PS4_PROFILE_JSON_OBJ := $(PS4_BUILD_DIR)/profile_json.o
PS4_PROFILE_FILE_OBJ := $(PS4_BUILD_DIR)/profile_file.o
PS4_IPC_OBJ := $(PS4_BUILD_DIR)/ipc.o
PS4_IPC_SENDER_OBJ := $(PS4_BUILD_DIR)/ipc_sender.o
PS4_CRT_OBJ := $(PS4_BUILD_DIR)/crtprx.o

PS4_INPUTDIAG_ELF := $(PS4_BUILD_DIR)/KairoPad_InputDiag.elf
PS4_INPUTDIAG_OELF := $(PS4_BUILD_DIR)/KairoPad_InputDiag.oelf
PS4_INPUTDIAG_PRX := $(PS4_BUILD_DIR)/KairoPad_InputDiag.prx

.PHONY: ps4-inputdiag ps4-inputdiag-elf ps4-inputdiag-clean ps4-mapdiag ps4-kairopad-plugin

$(PS4_DIAG_OBJ): src/platform/ps4/input_diag.c include/kairopad/platform/ps4/input_backend.h include/kairopad/platform/ps4/ipc_sender.h include/kairopad/ipc.h include/kairopad/input.h include/kairopad/mapper.h include/kairopad/profiles.h include/kairopad/platform/ps4/profile_file.h include/kairopad/profile_loader.h include/kairopad/profile_json.h include/kairopad/platform/ps4/log.h Makefile | $(PS4_BUILD_DIR)
	@test -f "$(GOLDHEN_SDK)/include/Utilities.h" || (echo "Missing GoldHEN Utilities.h: $(GOLDHEN_SDK)/include/Utilities.h"; exit 1)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE $(PS4_PLUGIN_LOG_FLAGS) $(PS4_PLUGIN_INCLUDE_FLAGS) -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_MAPPER_OBJ): src/core/mapper.c include/kairopad/mapper.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_PROFILE_OBJ): src/profiles/warzone_qwertz.c include/kairopad/profiles.h include/kairopad/mapper.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_PROFILE_LOADER_OBJ): src/core/profile_loader.c include/kairopad/profile_loader.h include/kairopad/profiles.h include/kairopad/mapper.h include/kairopad/game_detector.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_PROFILE_JSON_OBJ): src/core/profile_json.c include/kairopad/profile_json.h include/kairopad/profile_loader.h include/kairopad/mapper.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_PROFILE_FILE_OBJ): src/platform/ps4/profile_file.c include/kairopad/platform/ps4/profile_file.h include/kairopad/profile_json.h include/kairopad/profile_loader.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_IPC_OBJ): src/core/ipc.c include/kairopad/ipc.h include/kairopad/mapper.h include/kairopad/input.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_IPC_SENDER_OBJ): src/platform/ps4/ipc_sender.c include/kairopad/platform/ps4/ipc_sender.h include/kairopad/ipc.h include/kairopad/mapper.h | $(PS4_BUILD_DIR)
	$(PS4_CC) --target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -fvisibility=hidden -fPIC -mstackrealign -funwind-tables -Wall -Wextra -Wpedantic -Werror -O2 -std=c11 -c -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -Iinclude -o "$@" "$<"

$(PS4_CRT_OBJ): $(GOLDHEN_SDK)/crt/crtprx.c | $(PS4_BUILD_DIR)
	@test -f "$<" || (echo "Missing GoldHEN CRT: $<"; exit 1)
	$(PS4_CC) --target=x86_64-pc-linux-gnu -ffreestanding -nostdlib -fno-builtin -fPIC -mstackrealign -isysroot "$(PS4_TOOLCHAIN)" -isystem "$(PS4_TOOLCHAIN)/include" -c -o "$@" "$<"

$(PS4_INPUTDIAG_ELF): $(PS4_CRT_OBJ) $(PS4_INPUT_OBJ) $(PS4_DIAG_OBJ) $(PS4_MAPPER_OBJ) $(PS4_PROFILE_OBJ) $(PS4_PROFILE_LOADER_OBJ) $(PS4_PROFILE_JSON_OBJ) $(PS4_PROFILE_FILE_OBJ) $(PS4_IPC_OBJ) $(PS4_IPC_SENDER_OBJ)
	@test -f "$(PS4_TOOLCHAIN)/link.x" || (echo "Missing OpenOrbis linker script"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libSceLibcInternal.so" || (echo "Missing libSceLibcInternal"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libkernel.so" || (echo "Missing libkernel"; exit 1)
	@test -f "$(PS4_TOOLCHAIN)/lib/libSceSysmodule.so" || (echo "Missing libSceSysmodule"; exit 1)
	$(PS4_LD) -m elf_x86_64 -pie --export-dynamic --script "$(PS4_TOOLCHAIN)/link.x" -e _init --eh-frame-hdr -L"$(PS4_TOOLCHAIN)/lib" $(PS4_CRT_OBJ) $(PS4_INPUT_OBJ) $(PS4_DIAG_OBJ) $(PS4_MAPPER_OBJ) $(PS4_PROFILE_OBJ) $(PS4_PROFILE_LOADER_OBJ) $(PS4_PROFILE_JSON_OBJ) $(PS4_PROFILE_FILE_OBJ) $(PS4_IPC_OBJ) $(PS4_IPC_SENDER_OBJ) -lSceLibcInternal -lkernel -lSceSysmodule -o "$@"

$(PS4_INPUTDIAG_PRX): $(PS4_INPUTDIAG_ELF)
	@command -v "$(PS4_CREATE_FSELF)" >/dev/null 2>&1 || test -x "$(PS4_CREATE_FSELF)" || (echo "Missing create-fself: $(PS4_CREATE_FSELF) (set PS4_CREATE_FSELF=/path/to/create-fself)"; exit 1)
	$(PS4_CREATE_FSELF) -in="$<" -out="$(PS4_INPUTDIAG_OELF)" -lib="$@" --paid 0x3800000000000011

ps4-inputdiag-elf: $(PS4_INPUTDIAG_ELF)
	@echo "KairoPad Input Bridge ELF linked."

ps4-inputdiag: $(PS4_INPUTDIAG_PRX)
	@echo "KairoPad Input Bridge PRX created: $(PS4_INPUTDIAG_PRX)"

# Explicit GoldHEN plugin target; the system-side Virtual DS4 remains a
# separate, manually-started payload.
ps4-kairopad-plugin: ps4-inputdiag
	@echo "GoldHEN plugin ready: $(PS4_INPUTDIAG_PRX)"

ps4-mapdiag: ps4-inputdiag

ps4-inputdiag-clean:
	rm -f "$(PS4_INPUT_OBJ)" "$(PS4_DIAG_OBJ)" "$(PS4_MAPPER_OBJ)" "$(PS4_PROFILE_OBJ)" "$(PS4_PROFILE_LOADER_OBJ)" "$(PS4_PROFILE_JSON_OBJ)" "$(PS4_PROFILE_FILE_OBJ)" "$(PS4_IPC_OBJ)" "$(PS4_IPC_SENDER_OBJ)" "$(PS4_CRT_OBJ)" "$(PS4_INPUTDIAG_ELF)" "$(PS4_INPUTDIAG_OELF)" "$(PS4_INPUTDIAG_PRX)"

# Standalone GoldHEN system payload. Start this ELF manually; unlike the PRX,
# it is not configured in GoldHEN plugins.ini.
.PHONY: ps4-payload ps4-payload-check ps4-observer-probe ps4-observer-probe-check ps4-safe-observer ps4-safe-observer-check ps4-safe-observer-v6 ps4-safe-observer-v6-check ps4-safe-observer-v7 ps4-safe-observer-v7-check ps4-safe-lnc-observer ps4-safe-lnc-observer-check ps4-safe-payload ps4-safe-payload-check ps4-payload-clean

ps4-payload:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh

ps4-payload-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --check

# Read-only target probe: samples SystemService app ID/status; no IPC or VDA.
ps4-observer-probe:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --observer-probe

ps4-observer-probe-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --observer-probe-check

# Isolated observer build with a custom CRT/RTLD that excludes SDK kernel
# initialization, kernel-symbol fallbacks, process credential changes and patches.
ps4-safe-observer:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer

ps4-safe-observer-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer-check

# Separate ABI-derived SystemService probe; the v5 Safe Observer source stays unchanged.
ps4-safe-observer-v6:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer-v6

ps4-safe-observer-v6-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer-v6-check

# Transition-only probe: Big-App ID versus guarded focused-status tuple.
ps4-safe-observer-v7:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer-v7

ps4-safe-observer-v7-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-observer-v7-check

# Read-only LNC ABI probe using the audited Safe CRT/RTLD; no VDA or IPC.
ps4-safe-lnc-observer:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-lnc-observer

ps4-safe-lnc-observer-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-lnc-observer-check

# Full Virtual DS4 payload with the custom Safe CRT/RTLD, not the SDK kernel-patching CRT.
ps4-safe-payload:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-payload

ps4-safe-payload-check:
	OO_PS4_TOOLCHAIN="$(PS4_TOOLCHAIN)" PS4_PAYLOAD_SDK="$(PS4_PAYLOAD_SDK)" CLANG="$(PS4_PAYLOAD_CC)" LLD="$(PS4_PAYLOAD_LD)" scripts/build_ps4_payload.sh --safe-payload-check

ps4-payload-clean:
	rm -rf build/ps4_payload build/ps4_observer_probe build/ps4_safe_observer build/ps4_safe_observer_v6 build/ps4_safe_observer_v7 build/ps4_safe_lnc_observer build/ps4_safe_payload
	rm -f build/ps4/KairoPad_VirtualDS4.elf build/ps4/KairoPad_ObserverProbe.elf build/ps4/KairoPad_SafeObserver.elf build/ps4/KairoPad_SafeObserver_v6.elf build/ps4/KairoPad_SafeObserver_v7.elf build/ps4/KairoPad_LncObserverProbe.elf build/ps4/KairoPad_VirtualDS4_Safe.elf

# KairoPad Community Host Tests
COMMUNITY_GAME_DETECTOR_TEST := $(BUILD_DIR)/test_game_detector
COMMUNITY_PROFILE_LOADER_TEST := $(BUILD_DIR)/test_profile_loader
COMMUNITY_UPDATE_CHECKER_TEST := $(BUILD_DIR)/test_update_checker

$(COMMUNITY_GAME_DETECTOR_TEST): src/core/game_detector.c tests/test_game_detector.c include/kairopad/game_detector.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/core/game_detector.c tests/test_game_detector.c -o $@

$(COMMUNITY_PROFILE_LOADER_TEST): src/core/mapper.c src/profiles/warzone_qwertz.c src/core/profile_loader.c tests/test_profile_loader.c include/kairopad/profile_loader.h include/kairopad/profiles.h include/kairopad/mapper.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/core/mapper.c src/profiles/warzone_qwertz.c src/core/profile_loader.c tests/test_profile_loader.c -o $@

$(COMMUNITY_UPDATE_CHECKER_TEST): src/core/update_checker.c tests/test_update_checker.c include/kairopad/update_checker.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/core/update_checker.c tests/test_update_checker.c -o $@

.PHONY: community-test

community-test: $(COMMUNITY_GAME_DETECTOR_TEST) $(COMMUNITY_PROFILE_LOADER_TEST) $(COMMUNITY_UPDATE_CHECKER_TEST)
	./$(COMMUNITY_GAME_DETECTOR_TEST)
	./$(COMMUNITY_PROFILE_LOADER_TEST)
	./$(COMMUNITY_UPDATE_CHECKER_TEST)

test: community-test
# Add this block to the end of the existing KairoPad Makefile.
# It adds one isolated test and extends (does not replace) the existing test target.

COMMUNITY_PROFILE_JSON_TEST := $(BUILD_DIR)/test_profile_json

$(COMMUNITY_PROFILE_JSON_TEST): src/core/mapper.c src/core/profile_json.c tests/test_profile_json.c include/kairopad/profile_json.h include/kairopad/profile_loader.h include/kairopad/mapper.h include/kairopad/input.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/core/mapper.c src/core/profile_json.c tests/test_profile_json.c -o $@

.PHONY: profile-json-test
profile-json-test: $(COMMUNITY_PROFILE_JSON_TEST)
	./$(COMMUNITY_PROFILE_JSON_TEST)

test: profile-json-test

# Host test for the bounded local PS4 profile-file adapter.
COMMUNITY_PROFILE_FILE_TEST := $(BUILD_DIR)/test_profile_file

$(COMMUNITY_PROFILE_FILE_TEST): src/core/mapper.c src/profiles/warzone_qwertz.c src/core/profile_loader.c src/core/profile_json.c src/platform/ps4/profile_file.c tests/test_profile_file.c include/kairopad/platform/ps4/profile_file.h include/kairopad/profile_json.h include/kairopad/profile_loader.h include/kairopad/profiles.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DKP_PS4_PROFILE_DIRECTORY='"$(BUILD_DIR)/profile_file_fixture"' src/core/mapper.c src/profiles/warzone_qwertz.c src/core/profile_loader.c src/core/profile_json.c src/platform/ps4/profile_file.c tests/test_profile_file.c -o $@

.PHONY: profile-file-test
profile-file-test: $(COMMUNITY_PROFILE_FILE_TEST)
	mkdir -p "$(BUILD_DIR)/profile_file_fixture"
	cp profiles/default.json "$(BUILD_DIR)/profile_file_fixture/default.json"
	./$(COMMUNITY_PROFILE_FILE_TEST)

test: profile-file-test
