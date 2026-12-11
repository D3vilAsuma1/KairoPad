# KairoPad – Getting Started (English)

[Deutsche Anleitung](START_HERE_DE.md)

## Project goal

KairoPad converts input from a USB keyboard and mouse connected directly to a PlayStation 4 into virtual DualShock 4 input. The project is not tied to one game. The mapping engine stays game-agnostic; title-specific differences belong in profile data, not game-specific branches in the mapper.

KairoPad is an independent homebrew project for a PS4 running a compatible GoldHEN setup. It is not affiliated with or endorsed by Sony.

## Current status

- Native PS4 keyboard input through `libSceKeyboard`.
- Native PS4 mouse input through `libSceMouse`.
- Keyboard input is normalized using USB HID Keyboard/Keypad Usage IDs.
- The built-in German QWERTZ preset uses `WASD` for movement and the four arrow keys for D-Pad directions.
- Mouse movement is converted to the virtual DS4 right stick. It is **not** forwarded to games as native HID/Raw Input.
- A local schema-v3 `default.json` profile can be loaded, with the compiled C profile as a fallback if the file is absent or invalid.
- The GoldHEN input-bridge PRX sends KPAD-v1 UDP packets to a separate Virtual DS4 system payload.
- The maintainer reports four stable hours of GTA V (PS4) gameplay using the current build on a PS4 Slim with firmware 14.00 and GoldHEN v2.4b18.14. This is one hardware/software test result, not a guarantee of compatibility with all games or firmware versions.

## Host tests

A normal C11 compiler and Make are sufficient. No PS4 SDK is needed for the host tests.

```sh
make clean
make test
```

The host suite covers the mapper, arrow-key D-Pad bindings, profile validation and loading, JSON decoding, KPAD IPC encoding, lifecycle logic, update-version parsing, and Safe RTLD bounds helpers. These tests do not replace a PS4 build or on-console testing.

## Profiles

The built-in fallback profile is located at:

```text
src/profiles/warzone_qwertz.c
```

The local JSON default profile is:

```text
profiles/default.json
```

The PS4 PRX looks for the JSON file at:

```text
/data/KairoPad/profiles/default.json
```

The current profile adapter does not create this directory automatically. To use the JSON profile, create `/data/KairoPad/profiles/` on the PS4 and copy `profiles/default.json` there. If the file is missing, unreadable, or invalid, KairoPad uses the compiled C profile instead.

The current PRX loads the universal default profile. Automatic per-game profile selection and an on-console profile editor are not integrated yet. The files under `profiles/examples/` are examples/reference material and are not automatically selected.

## PS4 operation – overview

KairoPad has two separate components:

1. **Input bridge PRX:** reads the native keyboard and mouse, applies the selected profile, and sends KPAD-v1 packets over localhost UDP port `3233`.
2. **Virtual DS4 system payload:** receives those packets and writes virtual controller reports. It is a separate ELF and must be started manually through the GoldHEN Payload Loader. Do not add the ELF to `plugins.ini`.

The PRX is installed under `/data/GoldHEN/plugins/` and added as a global `[default]` entry in GoldHEN `plugins.ini`. The exact build commands, SDK path variables, and installation example are in [`BUILDING_PS4.md`](BUILDING_PS4.md) and [`PLUGIN_AND_IPC.md`](PLUGIN_AND_IPC.md).

Use the restricted Safe CRT/RTLD payload build for current development. The legacy `make ps4-payload` target is retained for research/reference only and must not be deployed. Review the build output and the target-specific API assumptions before testing a new payload on hardware.

The payload can be asked to stop with this file:

```text
/data/KairoPad.stop
```

## Compatibility and limitations

A successful test in one game does not prove universal compatibility. Keyboard/mouse behaviour, controller settings, system menus, Quick Menu, suspend/resume, and game-close transitions should be checked and documented separately. See [`GAME_COMPATIBILITY.md`](GAME_COMPATIBILITY.md) and [`COMPATIBILITY_TEST_PLAN.md`](COMPATIBILITY_TEST_PLAN.md).

Remember that KairoPad maps mouse deltas to DS4 right-stick values. The game receives controller input, so controller turn-speed limits, dead zones, and in-game sensitivity settings may affect aiming.

## Troubleshooting

- Confirm that the input bridge PRX is loaded by GoldHEN.
- Confirm that the separate Virtual DS4 payload was started manually.
- Check that the PRX and payload use the same KPAD protocol version and UDP port (`3233`).
- Check the PRX Klog output for keyboard, mouse, profile, and IPC status messages.
- Check `/data/KairoPad_Payload.log` for payload receive/lifecycle messages.
- Keep logs local when asking for help and remove account identifiers, console identifiers, network details, and other private information before sharing them.

## Build and contribution guides

- [PS4 build guide](BUILDING_PS4.md)
- [Plugin and IPC details](PLUGIN_AND_IPC.md)
- [Architecture](ARCHITECTURE.md)
- [Contribution guide](../CONTRIBUTING.md)
- [Security policy](../SECURITY.md)

For the German quick start, see [`START_HERE_DE.md`](START_HERE_DE.md).
