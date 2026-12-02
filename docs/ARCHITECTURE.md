# Architecture

## Layers

1. **Input backends (PS4-specific, not implemented yet):** enumerate/open USB keyboard and mouse devices, handle reconnect/disconnect, produce `KpInputSnapshot` values. Backend choices must be proven against the target firmware and exact SDK headers. IME events, keyboard service APIs, and mouse service APIs are candidates to test, not interchangeable assumptions.
2. **Mapping core (implemented):** pure C translation from a normalized snapshot to a logical DS4 state. No Orbis headers, NIDs, syscalls, GoldHEN hooks, or platform structs.
3. **Transport (not implemented):** versioned, validated local IPC between the unprivileged input reader and the virtual-pad writer. Reject malformed, stale, out-of-range, or invalid packets; clear to neutral on timeout.
4. **Virtual-pad backend (not implemented):** the smallest possible system-side component that creates/owns a virtual DS4 and submits reports. Device ownership and current logged-in user association must be validated explicitly.
5. **Diagnostics:** counters and structured logs across each layer so a game-specific failure can be localized.

## Why separate these layers?

A key can be read correctly but mapped incorrectly; a mapped state can be transmitted but rejected by the virtual pad; a virtual pad can receive reports while a game does not treat it as the active player's controller. Keeping boundaries explicit makes those failure modes measurable.

## Compatibility investigation: BO3 vs GTA V

The previous prototype was reported to work in Black Ops III but not GTA V. This is an observation, not an established cause. The new project will compare the same reproducible test sequence across the system UI, BO3, and GTA V while recording:

- keyboard/mouse device open and read status;
- raw key/button and mouse-delta counts;
- normalized input snapshot;
- mapped logical buttons/axes;
- IPC sequence and receiver count;
- virtual device ID and assigned user ID;
- virtual-pad submission return values and cadence;
- last-input timestamp and neutral-timeout transitions;
- game title ID/version and whether the same PS4 user is active.

Never infer game compatibility from a successful plugin load alone.
