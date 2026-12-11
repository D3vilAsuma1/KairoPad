# Architecture

## Design rule: game-agnostic core

The mapping core consumes a normalized keyboard/mouse snapshot and a validated `KpProfile`, then emits logical DS4 state. It does not inspect game names, Title IDs, CUSA IDs, process names, or game versions. Title-specific differences must remain data-only profile choices and must not introduce title branches into the core.

## Runtime components

1. **PS4 input bridge (`src/platform/ps4/input_backend.c`):** reads the native keyboard API from `libSceKeyboard` and mouse reports from `libSceMouse`, then publishes a normalized `KpInputSnapshot`. Keyboard codes are USB HID Keyboard/Keypad Usage Page `0x07` physical usages. The PS4 API signatures and data layout are based on the separately tested native keyboard diagnostic and the current FW 14.00 target path; they are not represented as a public Sony ABI guarantee.
2. **Profile (`KpProfile`):** describes WASD movement, mouse sensitivity, Y inversion, diagonal normalization, and keyboard/mouse button bindings. The current built-in `warzone_qwertz` profile has 21 bindings, including arrow-key D-Pad directions. Its tested sensitivity is `1048576u`; do not change this value without a separately measured sensitivity test.
3. **Mapping core (`src/core/mapper.c`):** pure C mapping from normalized input snapshots and validated profile data to logical DS4 controls. It has no PS4 SDK dependency and is covered by host unit tests.
4. **Local profile adapter (`src/platform/ps4/profile_file.c`):** loads and validates the schema-v3 universal `default.json` from `/data/KairoPad/profiles/default.json`. If the file cannot be loaded or decoded, the compiled `KP_PROFILE_WARZONE_QWERTZ` profile is used. The current PRX calls this default-profile adapter with no active game identity; game-specific file auto-selection is not yet wired into the runtime.
5. **KPAD transport:** the PRX sends version-1, 32-byte UDP datagrams to `127.0.0.1:3233`. Packets contain a sequence number, logical buttons/axes/triggers, reserved fields, and CRC32. The codec has host tests; sender and receiver are implemented in the PS4 components.
6. **System payload:** the separate manually launched GoldHEN payload observes the Big App and focused app through the PS4 SystemService observer, receives KPAD state, and submits Virtual DS4 reports. It is not a global `plugins.ini` entry. The payload's stop file is `/data/KairoPad.stop` and its log is `/data/KairoPad_Payload.log`.

## Input semantics

- `key_bits` is a 256-bit set indexed by USB HID Usage Page `0x07` usage ID.
- `mouse_buttons` contains normalized mouse-button bits.
- `mouse_dx` and `mouse_dy` are deltas accumulated since the previous snapshot.
- `wheel_y` is a signed per-snapshot delta: positive is wheel up, negative is wheel down.
- Backends clear one-shot deltas after publishing a snapshot and release held state on disconnect.
- Mouse movement is mapped to virtual DS4 right-stick values. KairoPad does not pass Raw Input/HID mouse reports directly into the game.

## Profile contract

- Profiles are data and are validated before use.
- Multiple inputs may map to the same DS4 action.
- Simultaneous keyboard and mouse button actions are combined into the logical output state.
- Digital L2/R2 bindings produce fully pressed trigger values.
- `rx`/`ry` represent mouse-derived stick values for one input snapshot. The payload must not repeatedly integrate the same delta as new movement.

## Compatibility evidence and limits

The maintainer reports four hours of stable GTA V (PS4) gameplay with the current build on PS4 Slim FW 14.00 / GoldHEN v2.4b18.14. This is one target-specific result, not a certification of all PS4 games or firmware versions. The current compatibility matrix records the evidence and remaining test categories.

## Manual system-payload lifecycle

The Virtual DS4 writer is a separate system-side payload, not a GoldHEN plugin entry. The user starts it manually through GoldHEN Payload Loader. The PS4 observer combines `sceSystemServiceGetAppIdOfBigApp` with the guarded tuple from `sceSystemServiceGetAppFocusedAppStatus`. On FW 14.00, the first focused-status word was observed as the focused app ID. The lifecycle distinguishes a focused game, System UI focus, a closed game, and unknown/error states. A tracked session requires three consecutive close observations before requesting shutdown. While System UI has focus or the state is unknown, input is drained/discarded and the virtual device is kept neutral.

The relevant ABI and lifecycle details are documented in [`SAFE_OBSERVER_V6_ABI.md`](SAFE_OBSERVER_V6_ABI.md) and [`SAFE_RUNTIME_LNC_PROBE.md`](SAFE_RUNTIME_LNC_PROBE.md). Those documents record target-specific reverse-engineering evidence and should not be treated as general Sony API documentation.
