# KairoPad

**Local USB keyboard & mouse input bridge for PlayStation 4 (GoldHEN).**

KairoPad is an independent, open-source project focused on turning a USB keyboard and mouse connected to a PS4 into a virtual DualShock 4 input stream. Its first preset is a Warzone-inspired QWERTZ layout.

> **Status: early development / host-testable core only.** The current repository contains a game-agnostic, platform-independent mapping core, a data-driven Warzone-inspired QWERTZ preset, tests, and the engineering plan. The PS4 keyboard, mouse, and virtual-pad backends are deliberately not implemented yet. Do not expect a working PS4 plugin or payload from this scaffold.

## Project goals

- Read locally attached USB keyboard and mouse input on the PS4.
- Translate input to a virtual DS4 state through a small, well-defined mapping core.
- Ship a Warzone-inspired German QWERTZ preset, with configurable sensitivity and bindings.
- Keep the mapper game-agnostic: no game names, CUSA IDs, process checks, or title-specific branches in the core.
- Investigate and document title compatibility instead of assuming that a working result in one game proves compatibility with every game.
- Keep normal userland input handling separate from the smallest possible virtual-pad backend.
- Build and test the mapping core on a normal Linux host without requiring the PS4 SDK.

## What KairoPad is not (yet)

- Not a PKG installer or settings app.
- Not a network/phone/desktop streaming controller.
- Not a kernel patch or credential-escalation project.
- Not yet a complete PS4 GoldHEN plugin or system payload.

## Architecture

```text
USB keyboard ─┐
              ├─> PS4 input backends ─> normalized input snapshot
USB mouse ────┘                               │
                                              v
                                      KairoPad mapping core
                                       (host-testable C)
                                              │
                                              v
                                      logical DS4 state
                                              │
                                              v
                                   PS4 virtual-pad backend
                                              │
                                              v
                                      game / PS4 system
```

The mapping core accepts a normalized HID-usage-based input snapshot and a validated profile. The Warzone-inspired QWERTZ preset is data supplied to the mapper, not a special game-specific code path. Any optional game preset must remain data-only.

The native PS4 backends are a separate layer. Their function signatures, ABI, device ownership, and behavior must be confirmed against the exact OpenOrbis and GoldHEN SDKs available to the developer before implementation. No guessed NIDs or undocumented structure layouts belong in the shared mapping core.

## Warzone-inspired QWERTZ preset (initial proposal)

| Keyboard / mouse | Logical DS4 output | Intended action |
|---|---|---|
| `W A S D` | Left stick | Move |
| Mouse movement | Right stick | Aim / look |
| Left mouse | R2 | Fire |
| Right mouse | L2 | Aim down sights |
| `Space` | Cross | Jump / mantle |
| Left Shift | L3 | Tactical sprint |
| `C` or Left Ctrl | Circle | Crouch / slide / prone context |
| `R` or `F` | Square | Reload / interact context |
| `Q` | L1 | Tactical equipment |
| `G` | R1 | Lethal equipment |
| `E` | R3 | Melee |
| `1` or `2`, mouse wheel | Triangle | Weapon / equipment action |
| Middle mouse | D-pad Up | Ping (game-dependent) |
| `M` | Touchpad click | Map (game-dependent) |
| Escape | Options | Pause / menu |

This is a configurable starting point, not a claim that every Warzone version uses identical defaults. Key values are USB HID Keyboard/Keypad Usage Page 0x07 physical usages, not localized character codes. The current JSON file is a human-readable reference; runtime JSON loading is not implemented yet. The same mapper can be used with any profile, independent of the foreground game.

## Build and run host tests

Requirements: a C11 compiler and Make.

```sh
make test
```

This compiles only the platform-independent mapping core and its tests. It does not need the OpenOrbis toolchain.

## PS4 development prerequisites (later phase)

- PS4 with a compatible GoldHEN installation.
- OpenOrbis PS4 Toolchain and a matching GoldHEN Plugin SDK.
- Exact SDK versions recorded in `docs/BUILDING_PS4.md` before backend work begins.
- A test matrix covering at least the PS4 system UI, Call of Duty: Black Ops III, and Grand Theft Auto V.

SDKs and Sony proprietary files are not included in this repository. Do not commit SDK files, PRXs, ELF/SELF/PKG binaries, account data, console logs containing personal information, or private credentials.

## Compatibility status

See [`docs/GAME_COMPATIBILITY.md`](docs/GAME_COMPATIBILITY.md) and [`docs/COMPATIBILITY_TEST_PLAN.md`](docs/COMPATIBILITY_TEST_PLAN.md). Current user-reported observation: the previous prototype worked in Black Ops III but did not behave as expected in GTA V. The cause is **unknown** and remains an explicit investigation item.

## Roadmap

1. Host-tested, profile-driven, game-agnostic logical mapping core (this scaffold).
2. PS4 input diagnostics: keyboard and mouse presence, key/button events, mouse deltas, and reconnect behavior.
3. Virtual-pad diagnostics: device creation, owner/user assignment, insert return codes, report cadence, and neutral timeout.
4. Side-by-side title tests (system UI, BO3, GTA V) with identical input sequences.
5. Implement the production PS4 backends using verified SDK declarations.
6. Add runtime profile loading/editing and user configuration.
7. Add optional release packaging only after the runtime is stable.

## License

KairoPad's original source is licensed under the MIT License. Third-party SDKs and dependencies retain their own licenses; see [`THIRD_PARTY.md`](THIRD_PARTY.md).

## Game-agnostic design

See [`docs/GAME_AGNOSTIC_DESIGN.md`](docs/GAME_AGNOSTIC_DESIGN.md) for the universal compatibility approach and profile policy. The first built-in preset is Warzone-inspired QWERTZ; it is not a game-specific code path.
