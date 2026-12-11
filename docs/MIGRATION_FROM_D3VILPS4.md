> **Historical migration notes:** this file records the earlier IME-based port. The current KairoPad input backend has since moved to native `libSceKeyboard` polling plus `libSceMouse`; use `docs/ARCHITECTURE.md` and `src/platform/ps4/README.md` for the current implementation.

# Migration from D3vilPS4

This document records the evidence-backed parts of the D3vilPS4 prototype that
KairoPad is reusing. The original D3vilPS4 project is left untouched.

## Reused implementation findings

### Keyboard: prefer the tested IME route

D3vilPS4 tested `libSceKeyboard` (`sceKeyboardInit/Open/ReadState/Close`), but its
runtime diagnostic reported a connected device with `intercepted=0`; it was
not a reliable input path on the tested setup. KairoPad therefore starts with
the separate `libSceIme` route that was observed working in D3vilPS4:

- IME sysmodule ID: `0x0095`.
- Dynamically resolved exports: `sceImeKeyboardOpen`, `sceImeUpdate`, and
  optional `sceImeKeyboardClose`.
- Observed event IDs: 256 open, 257 key down, 258 key up, 259 repeat,
  260 connection, 261 disconnection, 262 abort.
- Event keycodes are consumed as HID Usage Page 0x07 usages, matching KairoPad's
  `KpInputSnapshot` bitset.
- Left Shift raw status bit `0x0200` was directly observed on the original PS4.

The IME event/parameter structs in `input_backend.c` are community-reconstructed
ABI definitions carried over from the tested D3vilPS4 prototype. They are not
Sony-published declarations. Their sizes and offsets are guarded by compile-time
assertions. Re-validate them on each newly supported firmware/SDK combination.

### Mouse: reuse the observed 40-byte record

D3vilPS4 dynamically resolved `sceMouseInit`, `sceMouseOpen`, `sceMouseRead`,
and `sceMouseClose` from `libSceMouse.sprx`. The read record was measured as
40 bytes with these verified offsets:

- timestamp `0x00`
- connected `0x08`
- buttons `0x0C`
- X `0x10`
- Y `0x14`
- wheel `0x18`
- tilt `0x1C`
- reserved bytes `0x20`

KairoPad keeps compile-time size/offset assertions and a dedicated 5 ms reader
worker. On the user's Victsing mouse, button bits were confirmed as left `0x01`,
right `0x02`, middle `0x04`. Additional mouse button bits are not assumed.

The original mapping only tested whether wheel delta was nonzero; its sign
convention was not established in the supplied test evidence. KairoPad passes
the signed delta through unchanged pending a direction test on the target.

### User association

D3vilPS4 loaded UserService, called `sceUserServiceInitialize` and
`sceUserServiceGetInitialUser`, and used `sceUserServiceGetLoginUserIdList` as a
read-only fallback when the initial-user lookup did not return a user. The
service was kept alive while keyboard/mouse handles were open and terminated
only when the plugin had initialized it itself. KairoPad preserves that
lifecycle policy.

### Worker isolation and stale-input safety

D3vilPS4 kept the mouse reader and IME updater on separate workers. The mapper /
IPC worker ran separately at approximately 100 Hz. If `sceImeUpdate` stopped
completing for about 250 ms, keyboard state was cleared while mouse forwarding
continued. KairoPad's first backend preserves this separation and stale-key
clearing policy. Its polling API should be called at approximately 100 Hz for
the 25-poll watchdog to represent about 250 ms.

## Explicitly not migrated

- The old native `libSceKeyboard` worker is not enabled as the primary keyboard
  backend because it did not report intercepted input on the tested setup.
- Kernel symbol fingerprinting, memory-protection probes, relocator code,
  detour diagnostics, and any `scePadRead` / `scePadReadState` hooks are not
  part of KairoPad.
- No kernel patching, credential modification, or game-process patching is
  used.
- The Virtual DS4 writer and Klog-based DeviceId/owner watcher have now been
  adapted into `src/platform/ps4/payload/virtual_ds4.c`, behind KairoPad's own
  `KpOutputState` interface. The direct-device Add/Insert/Delete signatures,
  32-byte AddDevice parameter, 120-byte pad sample and MBus/klog handle discovery
  are based on the user's previously working target implementation. The KairoPad
  port still needs its own build and runtime verification on PS4 FW 14.00.

## Compatibility principle

The input backend produces only normalized keyboard/mouse snapshots. It does
not know the current game, title ID, CUSA ID, process name, or game version.
The profile-driven KairoPad mapping core then produces a logical DS4 state.
Game compatibility is measured at the transport, virtual-device ownership,
and game-consumption layers; it is not hard-coded into the mapper.

## Licensing / provenance note

The supplied D3vilPS4 migration archive includes the upstream
`PS4-AnyController/LICENSE` and `NOTICE`. KairoPad vendors only the Klog watcher,
Klog parser, payload logger and ELF export helper required for Virtual DS4
DeviceId discovery and payload diagnostics. Both MIT files are retained in
`third_party/PS4-AnyController/`. The standalone payload also uses the external
`ps4-payload-sdk` GPL-3.0 CRT; see `THIRD_PARTY.md` for the binary licensing
consequence.
