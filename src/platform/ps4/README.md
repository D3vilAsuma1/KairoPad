# PS4 backend status

## Active input backend

`input_backend.c` is the active PS4-native keyboard/mouse input backend.

- Keyboard: `libSceKeyboard` (`sceKeyboardInit`, `sceKeyboardOpen`, `sceKeyboardReadState`, and `sceKeyboardClose`) resolved from `libSceKeyboard.sprx`.
- Mouse: `libSceMouse` using the target-tested mouse report path.
- User association: UserService resolves the current signed-in user for device handles.
- Workers: keyboard and mouse acquisition are separate workers; the mapping loop polls normalized state at approximately 100 Hz.
- Output contract: workers publish into `KpInputSnapshot`; no game-specific mapping logic lives in this backend.

The keyboard report's keycode entries are normalized as USB HID Keyboard/Keypad Usage Page `0x07` usages. The current native keyboard API layout and function signatures are based on the isolated diagnostic and PS4 Slim FW 14.00 testing; they are not claimed as a universal published Sony ABI.

## Build checks

```sh
make ps4-input-check
make ps4-kairopad-plugin
```

These targets require external OpenOrbis and GoldHEN SDK installations. See [`../../../docs/BUILDING_PS4.md`](../../../docs/BUILDING_PS4.md).

## Diagnostics

The active plugin reports `[KairoPad][NativeKeyboard]` startup/read errors and `[KairoPad][InputDiag][Keyboard]` counters, including open/connected/stale state, read count, read errors, last return code and modifier bitmap. A separate `keyboard_native_diag.c` plus `Makefile.keyboard-native-diag` remains available for isolated API troubleshooting.

## Legacy IME work

Earlier migration work used `libSceIme`. Those ABI notes are retained in [`../../../docs/MIGRATION_FROM_D3VILPS4.md`](../../../docs/MIGRATION_FROM_D3VILPS4.md) as historical context only. The current active input path is native `libSceKeyboard` polling.
