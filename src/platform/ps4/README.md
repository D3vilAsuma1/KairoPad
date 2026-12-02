# PS4 backend status

## Input-only backend (first migration stage)

`input_backend.c` is the first KairoPad port of the tested D3vilPS4 keyboard and
mouse path. It uses:

- `libSceIme` for keyboard events (the tested path; not native
  `libSceKeyboard` polling as the primary source);
- `libSceMouse` for mouse reports;
- UserService to associate input handles with the logged-in user;
- independent IME and mouse workers;
- `KpInputSnapshot` as the only output to the game-agnostic mapping core.

This backend is PS4-only and must be compiled with the exact OpenOrbis and
GoldHEN SDK paths for the target. `make ps4-input-check` compiles this file to an
object; it does not link a PRX, build a payload, or produce a PKG.

### Important ABI and lifecycle caveats

- The IME event structures are community-reconstructed and are documented in
  `docs/MIGRATION_FROM_D3VILPS4.md`. They were tested in the D3vilPS4 prototype
  on PS4 FW 14.00 / GoldHEN 2.4b18.14, not verified across all firmware.
- The mouse report is guarded by 40-byte size and offset assertions.
- `kp_ps4_input_poll()` should be called at roughly 100 Hz; the IME stale-state
  watchdog counts 25 poll cycles.
- `sceImeUpdate` may block. If the IME worker does not return, shutdown will
  not close device handles or terminate UserService underneath that worker.
- Only left/right/middle mouse bits (0x01/0x02/0x04) are currently normalized.
  The mouse-wheel sign needs a target-side test.

## Deferred

The system-side Virtual DS4 implementation, UDP transport, klog device ID /
owner watcher, packaging and installer are intentionally not enabled in this
stage. No game-specific code, title IDs or process inspection belongs here.
