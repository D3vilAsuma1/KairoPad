# KairoPad

**A local USB keyboard-and-mouse to virtual DualShock 4 bridge for PlayStation 4 (GoldHEN).**

**Current source version: `1.3.0-beta.1` (beta).**

KairoPad reads a USB keyboard and mouse connected directly to a PS4, maps their input to logical DualShock 4 controls, and forwards that state to a separately started system payload that owns a virtual DS4. The mapping core is game-agnostic: it does not contain game-name, CUSA-ID, process-name, or title-version branches.

> **Development status: beta.** The maintainer reports a stable four-hour GTA V (PS4) gameplay test with the current KairoPad build on a PS4 Slim running firmware 14.00 and GoldHEN v2.4b18.14. This is a hardware-specific user test, not a claim of compatibility with every PS4 title or firmware.

## Current features

- Native PS4 keyboard input through `libSceKeyboard` and mouse input through `libSceMouse`.
- USB HID Keyboard/Keypad Usage Page `0x07` normalization.
- Built-in German QWERTZ mapping: `WASD` movement, mouse movement mapped to the DS4 right stick, mouse buttons/triggers, and keyboard buttons.
- Arrow keys mapped to D-Pad Up/Down/Left/Right.
- 32-bit Q8 mouse sensitivity setting; the currently tested preset uses `1048576u` (4096x Q8 gain). This known-good value is intentionally kept in the current preset.
- A validated, game-agnostic mapping core with host tests.
- A local schema-v3 JSON default-profile loader with a compiled C-profile fallback.
- KPAD v1 UDP input transport over `127.0.0.1:3233` between the GoldHEN PRX and the separate system payload.
- A manually started system payload with SystemService app-focus observation and a Virtual DS4 writer.

## Important input behaviour

KairoPad uses PS4-native APIs to read the physical USB devices, but it does **not** inject raw HID mouse input directly into the game. Mouse deltas are converted into virtual DS4 right-stick values. The game therefore receives controller input; controller turn-speed limits, dead zones, and in-game controller settings can affect the result.

## Architecture

```text
USB keyboard ──> libSceKeyboard ─┐
                                 ├─> normalized HID input snapshot
USB mouse ─────> libSceMouse ────┘
                                           │
                                           v
                                  game-agnostic mapper
                                  + selected profile
                                           │
                                           v
                                  logical DS4 state
                                           │
                              KPAD v1 / UDP loopback:3233
                                           │
                                           v
                              GoldHEN system-side payload
                                │                    │
                                v                    v
                         app-focus observer    Virtual DS4 writer
```

The keyboard/mouse bridge is a GoldHEN PRX configured as a global `[default]` plugin entry. The Virtual DS4 writer is a separate ELF and must be started manually through the GoldHEN Payload Loader; it is not a `plugins.ini` entry.

## Profiles

The active universal preset is represented in two places:

- `src/profiles/warzone_qwertz.c` is the compiled fallback profile.
- `profiles/default.json` is the schema-v3 local default profile.

The PS4 profile adapter looks for `/data/KairoPad/profiles/default.json`. If that file or directory is absent, KairoPad falls back to the compiled QWERTZ profile. Create the directory and copy the JSON file there only when you want to use the file-based default. The current PRX loads the universal default; automatic per-game profile selection and a profile editor are not yet integrated.

The repository also contains example game-profile/manifest material under `profiles/examples/`. It is reference material and is not automatically selected by the current PS4 PRX.

## Build and tests

Host development requires a C11 compiler and Make:

```sh
make clean
make test
```

The host suite covers mapping, arrow-key D-Pad bindings, profile validation and loading, JSON decoding, KPAD IPC encoding, lifecycle logic, update-version parsing, and Safe RTLD bounds. No PS4 SDK is needed for these tests.

PS4 build prerequisites and exact commands are documented in [`docs/BUILDING_PS4.md`](docs/BUILDING_PS4.md). The OpenOrbis Toolchain, GoldHEN Plugin SDK, and `ps4-payload-sdk` are external dependencies and are not included in this repository. Before the first public push, run `scripts/github-preflight.sh` from your actual Git checkout and follow [`docs/RELEASE_CHECKLIST.md`](docs/RELEASE_CHECKLIST.md).

## Compatibility

Compatibility is title- and firmware-dependent. The current user-reported four-hour GTA V PS4 test is recorded in [`docs/GAME_COMPATIBILITY.md`](docs/GAME_COMPATIBILITY.md). Broader testing across the PS4 system UI, additional games and firmware versions remains open. Do not interpret one successful title test as universal compatibility.

## Safety and project boundaries

- KairoPad is intended for local, user-authorized PS4 homebrew use.
- The mapping core remains game-agnostic; game-specific behaviour belongs in data-only profiles.
- The mouse is translated to DS4 right-stick input, not exposed to games as native Raw Input.
- No Sony SDK, proprietary system module, account data, console logs, PRX/ELF/PKG binary, or private credentials are distributed here.
- The original KairoPad source is MIT-licensed. Third-party components retain their own licences; see [`THIRD_PARTY.md`](THIRD_PARTY.md).

## Documentation

- [English quick start](docs/START_HERE_EN.md)
- [German quick start](docs/START_HERE_DE.md)
- [Architecture](docs/ARCHITECTURE.md)
- [PS4 build guide](docs/BUILDING_PS4.md)
- [Game compatibility matrix](docs/GAME_COMPATIBILITY.md)
- [Compatibility test plan](docs/COMPATIBILITY_TEST_PLAN.md)
- [Contributing](CONTRIBUTING.md)
- [Security policy](SECURITY.md)
- [Release checklist](docs/RELEASE_CHECKLIST.md)

## License

KairoPad original source files are provided under the MIT License. See [`LICENSE`](LICENSE) and [`THIRD_PARTY.md`](THIRD_PARTY.md) for third-party notices and build dependency information.

## 🌍 Community

Join the official **KairoPad Discord Community**!

Connect with other users, get support, report bugs, share ideas and follow the latest project updates.

[💙 Join the KairoPad Discord Server](https://discord.gg/f9UdUgwbGm)

🇩🇪 **German:** Our community welcomes German-speaking members.

🇬🇧 **English:** English-speaking members are equally welcome.

Both languages are equally supported in our community.

**KairoPad – Play. Map. Enjoy.**
