# Architecture

## Design rule: game-agnostic core

The mapping core does not detect games, title IDs, CUSA IDs, processes, or game versions. It consumes a normalized keyboard/mouse snapshot plus a profile and emits a logical DS4 state. The same core is intended to work across PS4 games that accept the corresponding standard DS4 controls.

A game-specific profile may change bindings or sensitivity data. It must not require game-specific branches in the mapper. Title compatibility quirks belong in separately documented optional profile data or platform/transport diagnostics, not in the core mapping algorithm.

## Layers

1. **Input backends (PS4-specific, not implemented yet):** enumerate/open USB keyboard and mouse devices, handle reconnect/disconnect, and produce `KpInputSnapshot` values. Keyboard codes are normalized to USB HID Keyboard/Keypad Usage Page 0x07 physical usages. Backend APIs and structures must be verified against the exact target SDK; no guessed prototypes or layouts.
2. **Profile data (implemented for the starter preset):** `KpProfile` describes movement keys, mouse sensitivity, Y inversion, diagonal normalization, and a list of keyboard/mouse-to-DS4 action bindings. `KP_PROFILE_WARZONE_QWERTZ` is data, not a special code path.
3. **Mapping core (implemented):** pure C translation from a normalized snapshot and a validated profile to a logical DS4 state. No Orbis headers, NIDs, syscalls, GoldHEN hooks, title detection, or platform structs.
4. **Transport (not implemented):** versioned, validated local IPC between the unprivileged input reader and the virtual-pad writer. Reject malformed, stale, out-of-range, or invalid packets; clear to neutral on timeout.
5. **Virtual-pad backend (not implemented):** the smallest possible system-side component that creates/owns a virtual DS4 and submits reports. Device ownership and current logged-in user association must be validated explicitly.
6. **Diagnostics:** counters and structured logs across each layer so a compatibility failure can be localized.

## Input snapshot contract

- `key_bits` is a 256-bit set indexed by USB HID Keyboard/Keypad Usage Page 0x07 usage ID.
- `mouse_buttons` contains normalized button bits.
- `mouse_dx` and `mouse_dy` are accumulated deltas since the previous snapshot.
- `wheel_y` is a signed per-snapshot delta: positive means wheel up, negative means wheel down.
- Backends must clear one-shot deltas after publishing a snapshot and must release all held state on device disconnect.

## Profile contract

- Profiles are data and are validated before use.
- One input may map to the same DS4 action as another input (for example C and Left Ctrl both map to Circle).
- Multiple inputs held simultaneously are combined by OR-ing button actions.
- L2/R2 digital bindings output fully pressed trigger values; analog trigger support can be added later without changing title compatibility logic.
- The current `profiles/*.json` file documents the built-in C profile. Runtime JSON parsing is not implemented yet.

## Game compatibility investigation

The previous prototype was reported to work in Black Ops III but not in GTA V. This is an observation about the old prototype, not proof of a game-specific cause. KairoPad's mapping algorithm remains game-agnostic. The same reproducible test sequence will be run in the system UI and a broad range of game genres while recording:

- keyboard/mouse device open and read status;
- raw key/button and mouse-delta counts;
- normalized input snapshot;
- selected profile ID and mapped logical buttons/axes;
- IPC sequence and receiver count;
- virtual device ID and assigned user ID;
- virtual-pad submission return values and cadence;
- last-input timestamp and neutral-timeout transitions;
- optional title ID/version as test metadata only.

Never add a BO3/GTA-specific conditional to the mapping core to mask a failure in a lower layer.
