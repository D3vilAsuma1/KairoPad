# Changelog

## Unreleased

No unreleased changes recorded.

## 1.3.0-beta.1 – 2026-12-11

### Current beta baseline
- Integrated native PS4 keyboard acquisition through `libSceKeyboard`; mouse acquisition remains through `libSceMouse`.
- Added arrow-key mappings for D-Pad Up, Down, Left and Right to the built-in QWERTZ profile and the schema-v3 default JSON profile.
- Kept the tested mouse sensitivity at `1048576u`.
- Corrected diagnostic output to report native keyboard open/read counters rather than legacy IME counters.
- Updated profile-file tests to expect 21 bindings and verify all four arrow-key D-Pad actions in both the JSON profile and compiled fallback.
- Recorded the maintainer's four-hour stable GTA V (PS4) gameplay test on PS4 Slim FW 14.00 / GoldHEN v2.4b18.14.

### Validation
- `make clean && make test` passed in the GitHub-preparation review worktree.
- PS4 runtime evidence is a maintainer-reported test on the hardware/firmware combination above; wider title and firmware coverage remains open.

## Earlier development notes (historical)

- Integrated the production lifecycle observer using only the two SystemService
  exports experimentally validated on PS4 FW 14.00: `GetAppIdOfBigApp` and
  `GetAppFocusedAppStatus`. The first focus-tuple word is used as the focused
  app ID; HOME and Quick Menu share the observed System UI ID. A tracked session
  is considered closed only after three consecutive no-Big-App + System UI
  observations. API errors, unexpected focus IDs, and a different Big App stay
  UNKNOWN and never count as close evidence. No LNC or UserService initialization
  is required by the production observer.
- Archive the bounded Safe Runtime LNC ABI probe as a research result. On FW
  14.00 it did not sample: UserService was already initialized, the standalone
  LncUtil module was unavailable at the tested paths, and `sceLncUtilInitialize`
  was not a direct SystemService Dlsym export. Private offset-derived LNC entry
  points and privilege/kernel bypasses are deliberately not used.
- Add separate `KairoPad_VirtualDS4_Safe.elf` build mode using the custom
  restricted CRT/RTLD. Preserve the legacy SDK-CRT ELF but mark it non-deployable
  because its startup chain performs kernel patching and process-context changes.
  At the time of this historical note, target runtime validation was pending. A later maintainer-reported four-hour GTA V gameplay test is recorded in the 1.3.0-beta.1 entry.
- Add an isolated experimental Safe Observer build with a custom CRT/RTLD,
  bounded ELF relocation handling, normal Dlsym-only imports, and no SDK kernel
  initialization/patch routines. The original ObserverProbe and Virtual DS4
  build modes remain separate.
- Harden the Safe Observer resolver with linker-derived boundaries for the RX
  text and both RW PT_LOAD ranges. Dynamic metadata must remain in its metadata
  segment and relocation writes must fit wholly inside a writable LOAD segment;
  add host tests for gaps, segment crossings, permissions and integer bounds.
- Tighten Safe RTLD symbol and relocation validation: check symbol bindings
  before handling absolute symbols, require defined function symbols to reside
  in the RX segment, and reject RELATIVE values outside an actual mapped byte.
  Extend host bounds tests for one-past-end and unmapped relocation values.

- Added KPAD v1: a fixed 32-byte localhost UDP packet with sequence numbers, validated logical button/axis/trigger state, reserved flags and CRC32. Added host tests for round-trip, bad header/length, CRC, reserved fields, semantic button bounds, sequence zero and wraparound.
- Added a PS4 PRX UDP sender and nonblocking system-payload receiver on localhost port 3233. Receiver handles packet bursts, mouse-delta samples, sequence rebasing after quiet/resume and neutral-on-timeout.
- Added a standalone manually-started GoldHEN system-payload entry point, SystemService focus-aware Big-App observer, Virtual DS4 adapter, MBus/klog DeviceId watcher, and ordered neutral/delete/IPC shutdown.
- Ported the user's previously working D3vilPS4 VDA flow and preserved the supplied PS4-AnyController MIT LICENSE and NOTICE. Documented that the externally supplied ps4-payload-sdk CRT is GPL-3.0 and affects the resulting payload binary.
- Added `make ps4-payload-check` and `make ps4-payload` targets plus a standalone payload build script. The user has confirmed a successful target compile and ELF link; FW 14.00 runtime validation remains pending, including SystemService focus/no-Big-App classification, neutral Quick Menu behaviour and automatic close shutdown.
- Updated manual start, stop-file, log-file, IPC and build documentation.


## 0.2.0-dev – game-agnostic mapping core

- Replaced the fixed Warzone-only mapper entry point with a validated, data-driven `KpProfile` API.
- Normalized keyboard snapshots to a 256-bit USB HID Usage Page 0x07 key set.
- Moved the Warzone-inspired QWERTZ bindings into a separate built-in profile.
- Added mouse wheel direction bindings and full digital L2/R2 actions.
- Added profile validation and custom-profile host tests.
- Clarified that game names and title IDs are compatibility test metadata, never core mapper branches.
- PS4 input and virtual-pad backends remain unimplemented pending SDK verification.

## [0.2.1-dev] - 2026-12-02

### Added
- First PS4 input-backend port based on the tested D3vilPS4 IME keyboard and mouse path.
- Normalized `KpInputSnapshot` output, independent IME/mouse workers, status counters, and stale-key clearing.
- Compile-only `make ps4-input-check` target; no PRX, system payload, or PKG is built.
- D3vilPS4 migration notes, ABI caveats, and third-party provenance documentation.

### Validation
- The PS4 input backend was compiled with the target toolchain and loaded through the diagnostic GoldHEN PRX.
- Keyboard and mouse input, mouse buttons/wheel, and same-instance keyboard/mouse hotplug were observed on PS4 Slim FW 14.00 / GoldHEN v2.4b18.14.

### Notes
- Virtual DS4, transport, Klog owner watcher, and packaging remain deferred.

## [0.2.2-dev] - 2026-12-02

### Added
- Wired `kp_mapper_map()` into the PS4 diagnostic monitor so every successful input snapshot is processed by the built-in QWERTZ profile.
- Added logical DS4 button/left-stick transition logs and compact right-stick sample aggregates for mapping diagnostics.
- Linked the mapping core and built-in profile into the diagnostic PRX build; added the `ps4-mapdiag` alias.
- Updated architecture, roadmap, build, and German start-here documentation to reflect the verified input stage and the pending mapping/Virtual DS4 stages.
- Documented transient mouse-aim and wheel-event semantics so a future higher-rate virtual-pad writer cannot accidentally replay one input sample multiple times.

### Validation
- Host mapper tests pass, including a regression test that confirms mouse-aim and wheel events do not persist into a fresh snapshot; AddressSanitizer and UndefinedBehaviorSanitizer runs also pass.
- `input_diag.c` passes a host syntax check using minimal Orbis declaration stubs.
- MappingDiag 1.01 was built and run on PS4; its mapping outputs were observed in Klog. Virtual DS4 output was not yet included at this stage. The later KPAD-sender PRX was subsequently target-built; its end-to-end transport remains to be tested.

- Added a standalone, manually-started ObserverProbe ELF that only loads SystemService/LncUtil modules and resolves target exports with Dlsym; it does not initialize LNC, query app state, open IPC, or create a Virtual DS4.
- Added isolated `ps4-observer-probe` and compile-only `ps4-observer-probe-check` build targets with a separate object directory.

## Payload pre-deployment review

- Use the PS4-declared `sceSystemServiceGetAppIdOfBigApp` export for the foreground Big App query; do not assume the similarly named PS5 LncUtil export exists on PS4.
- Bind UDP IPC before VDA creation; snapshots may queue while synchronous AddDevice/klog discovery runs, so discard that startup burst before beginning the game session.
- Use 32-bit output pointers for LncUtil launch/suspend state queries; the public OOSDK LNC C header typedefs its ABI `bool` as `int`.
- Block/discard input from the first confirmed `CLOSED` observation while the lifecycle core accumulates the remaining close confirmations.

## Target API ABI review follow-up

- Corrected the LncUtil `IsAppLaunched` / `IsAppSuspended` output pointer ABI to 32-bit integers. The public OOSDK LncUtil C header defines its compatibility `bool` as `int`; passing C99 `_Bool *` would be a one-byte buffer and could corrupt adjacent state.
- Clarified that the IPC socket is bound before synchronous VDA/klog startup, but snapshots queue until initialization returns; the queued startup burst is discarded before reports are forwarded.

### ObserverProbe v2
- Replaced the LncUtil module-load experiment with bounded, read-only sampling of the two exports actually present in FW 14.00 `libSceSystemService.sprx`: `sceSystemServiceGetAppIdOfBigApp` and `sceSystemServiceGetAppStatus`.
- `GetAppStatus` is called with an aligned, guard-protected 12-byte output buffer. Its three words are logged as opaque values; no field semantics are assumed.
- The 180-second sample window allows one run to capture idle, game launch, Quick Menu, return-to-game, and game-close transitions. No IPC or Virtual DS4 operation is performed.


## ObserverProbe v3

- Added Dlsym-only discovery for additional SystemService lifecycle/status candidates.
- Expanded the recommended FW 14.00 sampling sequence to include HOME-screen game suspension and resume, separately from the Quick Menu overlay.
- No unknown optional API is invoked.


### Safe Observer v6 – guarded SystemService lifecycle ABI probe

- Added a separate v6 Safe Observer source and build target; the existing v5 observer remains unchanged.
- Derived `sceSystemServiceGetAppFocusedAppStatus` output width as 12 bytes and `sceSystemServiceIsAppSuspended` as an app-ID plus one-byte output call from the supplied FW 14.00 `libSceSystemService.sprx` binary.
- Added compile-time guard-layout assertions and guarded runtime logging. The suspension value is marked valid only on a successful call with intact guards and a 0/1 output byte.
- Kept `GetStatus`, LNC, KairoPad IPC, and Virtual DS4 operations out of the v6 probe.
- Host tests and strict host-side source compilation pass; target compilation and v6 runtime validation remain pending on the user's PS4 development environment.

### Safe Observer v7 – transition-only focused-app sampling

- Added a separate v7 Safe Observer source and independent build/check targets; v5 and v6 remain unchanged.
- Samples `GetAppIdOfBigApp`, guarded `GetAppStatus`, and guarded `GetAppFocusedAppStatus`; retains all status words as raw values.
- Logs the initial observation and only subsequent raw-state changes, including an explicit equality comparison between focused-status word zero and the Big-App ID.
- Removes `IsAppSuspended` from the v7 probe because a successful call returning zero does not rule out the observed inner-request error path.
- Does not resolve/call `GetStatus` and does not use LncUtil, KairoPad IPC, or Virtual DS4.
- Host tests (mapper, lifecycle, IPC, Safe RTLD bounds), strict Clang syntax checking, Clang static analysis, and shell syntax validation pass in the review worktree; the OpenOrbis target build and PS4 runtime test remain to be run on the development PC.
