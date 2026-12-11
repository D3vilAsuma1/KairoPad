# Building KairoPad for PS4

## Required external tools

- OpenOrbis PS4 Toolchain (headers, import stubs, linker script and `create-fself`).
- GoldHEN Plugin SDK (plugin headers and PRX CRT).
- `clang-21`, `ld.lld-21`, Python 3 and `llvm-readelf-21` for standalone payload builds.
- `ps4-payload-sdk` for external headers/linker support used by the standalone payload build. See [`../THIRD_PARTY.md`](../THIRD_PARTY.md) before distributing payload binaries.

The Makefile defaults to toolchains under `$HOME/ps4dev/`. Override them for your own installation:

```sh
make ps4-kairopad-plugin \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  GOLDHEN_SDK="$HOME/ps4dev/GoldHEN_Plugins_SDK"
```

The standalone payload script defaults to `.tools/ps4-payload-sdk`. Override `PS4_PAYLOAD_SDK` when it is installed elsewhere:

```sh
make ps4-safe-payload-check \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  PS4_PAYLOAD_SDK="$HOME/ps4dev/ps4-payload-sdk"
```

## Host tests

Run before PS4 builds:

```sh
make clean
make test
```

This compiles and runs the platform-independent C test suite. It does not require the PS4 SDK.

## GoldHEN input bridge PRX

Build the keyboard/mouse input bridge:

```sh
make ps4-inputdiag-clean
make ps4-kairopad-plugin \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  GOLDHEN_SDK="$HOME/ps4dev/GoldHEN_Plugins_SDK"
```

Output: `build/ps4/KairoPad_InputDiag.prx`.

Copy the PRX to `/data/GoldHEN/plugins/` and add it as a global `[default]` entry in GoldHEN `plugins.ini`:

```ini
[default]
/data/GoldHEN/plugins/KairoPad_InputDiag.prx
```

The PRX reads keyboard state through `libSceKeyboard` and mouse input through `libSceMouse`, normalizes snapshots, maps them through the selected profile, and sends KPAD-v1 packets to `127.0.0.1:3233`.

## Optional local default profile

The PRX attempts to read:

```text
/data/KairoPad/profiles/default.json
```

The `profiles` directory is not automatically created by the current adapter. To use the JSON profile, create `/data/KairoPad/profiles/` on the PS4 and copy the repository's `profiles/default.json` there. If the file is absent, unreadable, or invalid, the PRX uses the compiled `KP_PROFILE_WARZONE_QWERTZ` fallback. The current runtime selects this universal default only; automatic per-game selection is not yet integrated.

## Manually started Virtual DS4 payload

The system payload is separate from the plugin and must be started manually through GoldHEN Payload Loader. Do not add its ELF to `plugins.ini`.

Use the restricted Safe CRT/RTLD build for current development:

```sh
make ps4-safe-payload-check \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  PS4_PAYLOAD_SDK="$HOME/ps4dev/ps4-payload-sdk"

make ps4-safe-payload \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  PS4_PAYLOAD_SDK="$HOME/ps4dev/ps4-payload-sdk"
```

Output: `build/ps4/KairoPad_VirtualDS4_Safe.elf`.

The legacy `make ps4-payload` target is retained as a research/reference build and uses the SDK CRT startup chain. Do not deploy the legacy ELF. The Safe path excludes that SDK CRT's kernel initialization/patch objects and uses KairoPad's restricted startup/relocation implementation. Review target imports and firmware assumptions before testing a new build.

The payload monitors the game/System UI lifecycle, receives KPAD v1 packets and writes Virtual DS4 reports. During HOME/Quick Menu or unknown focus it keeps the virtual device neutral; after the tracked game is confirmed closed, it requests orderly neutral/delete/exit. Manual stop file: `/data/KairoPad.stop`. Payload log: `/data/KairoPad_Payload.log`.

## Optional standalone native-keyboard diagnostic

The isolated `libSceKeyboard` diagnostic can still be built separately:

```sh
make -f Makefile -f Makefile.keyboard-native-diag ps4-keyboard-native-diag \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  GOLDHEN_SDK="$HOME/ps4dev/GoldHEN_Plugins_SDK"
```

This diagnostic is for API troubleshooting; normal KairoPad operation uses the integrated `input_backend.c` implementation.

## Build outputs and privacy

SDKs and Sony proprietary system files are external and must not be added to this repository. Do not commit PRX/ELF/SELF/PKG binaries, SDK directories, console logs, account/user identifiers, network credentials, local backups, `.orig` or `.rej` files.

## Research appendix: read-only SystemService ObserverProbe v5

The ObserverProbe is a separate, bounded 180-second ELF. It loads
`libSceSystemService.sprx` and samples the read-only
`sceSystemServiceGetAppIdOfBigApp` and `sceSystemServiceGetAppStatus` queries.
The latter receives a guarded three-word output buffer; the meanings of those
words remain unknown. If `sceSystemServiceGetAppIdOfMiniApp` resolves, the probe
also calls it. Other lifecycle/status candidates are checked with
`sceKernelDlsym` only and are not invoked. This probe does **not** load LncUtil,
open IPC, create a Virtual DS4, or modify game/controller state.

Build it on the development PC:

```sh
make ps4-observer-probe-check \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
make ps4-observer-probe \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain \
  PS4_PAYLOAD_SDK="/path/to/ps4-payload-sdk"
```

The compile-check target needs the OpenOrbis headers and compiler but does not
link the payload CRT. The full build creates
`build/ps4/KairoPad_ObserverProbe.elf`. Start this probe manually through
GoldHEN and retrieve `/data/KairoPad_ObserverProbe.log` over FTP. During the
sampling window, use this sequence: HOME idle, launch a game, open Quick Menu,
return to the game, go to HOME while leaving the game suspended, resume it, and
then close it. Export presence and successful resolution alone do not prove an
API's ABI or runtime semantics. Do not confuse this probe with the Virtual DS4
payload.

## Research appendix: Safe Observer prototype (custom CRT/RTLD)

The Safe Observer is a separate experimental build of the same bounded
ObserverProbe v5 sampling code. It does not link the third-party SDK's standard
CRT objects (`kernel.c`, `rtld.c`, `patch.c`, or `mdbg.c`) and does not call
`__kernel_init()`, `__rtld_init()`, or `__patch_init()`.

Its restricted startup code:

- clears the payload BSS and runs the payload entry point;
- applies only `R_X86_64_RELATIVE`, `R_X86_64_GLOB_DAT`,
  `R_X86_64_JMP_SLOT`, and `R_X86_64_64` relocations;
- resolves imports only through the normal `sys_dynlib_dlsym` syscall for the
  existing `libkernel` and `libSceLibcInternal` handles;
- rejects unknown `DT_NEEDED` libraries, unresolved strong imports, and
  unsupported relocation types;
- derives exact RX/RW LOAD bounds in a private linker-script copy, confines
  dynamic metadata reads to the metadata LOAD, and permits relocation writes
  only when the full target word lies inside one of the two RW LOAD segments;
- validates symbol bindings before resolving absolute symbols, restricts
  defined function symbols to the RX LOAD, and rejects RELATIVE relocation
  values that do not designate an actual byte in a loaded segment;
- has no kernel-symbol-table fallback and performs no credential, rootdir,
  jaildir, prison, or kernel-code modifications.

Unlike the original ObserverProbe v5, Safe Observer does not depend on
`libSceSysmodule.sprx` or call `sceSysmoduleLoadModuleInternal()`. It attempts
one normal `sceKernelLoadStartModule()` call for
`/system/common/lib/libSceSystemService.sprx`. This may fail in a restricted
process context; the Safe Observer deliberately does not bypass that failure
by changing process credentials or filesystem context. The sampling calls are
read-only queries, but loading SystemService and writing the diagnostic log
are still observable side effects.

Compile-check the new sources:

```sh
make ps4-safe-observer-check \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
```

Build the separate ELF:

```sh
make ps4-safe-observer \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain \
  PS4_PAYLOAD_SDK="$PWD/.tools/ps4-payload-sdk"
```

Output: `build/ps4/KairoPad_SafeObserver.elf`.
The log path after `main()` starts is `/data/KairoPad_SafeObserver.log`.
Failures before relocation completes are sent only to the kernel log because
the file logger's imports are not usable until relocation succeeds. The host
suite also exercises the segment-range helper (`make test`); this validates
range arithmetic and gap rejection, not the PS4 loader or live page mappings.

This is a custom runtime prototype, not yet target-validated. A successful PC
compile/link does not establish that the normal Dlsym syscall can resolve every
required import on the target firmware, nor that `sceKernelLoadStartModule()`
can load SystemService from the calling process context. Do not transfer or run
this ELF on the PS4 until its final dynamic section, relocation list, import
set, and startup behavior have been reviewed. The original ObserverProbe and
Virtual DS4 build modes remain separate and unchanged.

## Additional lifecycle edge-case checks (beyond the reported GTA V session)

- For a new firmware/build combination, recheck the two target-observed SystemService APIs in the integrated Safe
  payload: `sceSystemServiceGetAppIdOfBigApp` and
  `sceSystemServiceGetAppFocusedAppStatus`. The v6/v7 probes verified their
  direct Dlsym addresses, zero return codes, and guarded 12-byte focus output on
  FW 14.00. Only focus tuple word 0 is interpreted; words 1 and 2 stay opaque.
- The LNC ABI experiment is not a production dependency. Its PS4 run returned
  `0x80960003` from `sceUserServiceInitialize` (already initialized), could not
  load a separate `libSceLncUtil.sprx` (`0x80020002`), and could not resolve
  `sceLncUtilInitialize` by direct Dlsym from SystemService (`0x80020003`). It
  therefore performed no samples. Do not use unverified private LNC offsets or
  privilege/kernel changes to bypass this result.
- The reported four-hour GTA V session validates ordinary gameplay, not every lifecycle transition. Separately test HOME and Quick Menu neutral behaviour, three consecutive no-Big-App close confirmations, and exactly-once virtual DS4 deletion on shutdown. A different Big App and API errors must
  remain UNKNOWN and must not trigger automatic close.
- When changing the payload/VDA implementation, verify `scePadVirtualDeviceAddDevice` creates one device, the MBus/klog watcher identifies its exact DeviceId/handle, and the owner is the logged-in user.
- When changing the payload report path, verify 250 Hz `scePadVirtualDeviceInsertData`, button translation, trigger values, timeout-neutral behaviour and device deletion.
- Do not retry `AddDevice` automatically after an unobserved event: the call may
  have created an orphaned device even when the watcher failed to capture it.

Do not commit proprietary SDK files or built ELF/PRX/PKG binaries to the source
repository.

## Research appendix: Safe Observer v6 – guarded lifecycle ABI probe (FW 14.00)

The v6 probe is a separate ELF and does not replace v5. It uses the same custom
Safe CRT/RTLD and adds two SystemService calls whose argument handling was
examined in the user's uploaded FW 14.00 `libSceSystemService.sprx`
(SHA256 `8da1f5400e229ba5e58949c5be47d92387b45daacadb61c0b179ca40eaefa166`):

- `sceSystemServiceGetAppFocusedAppStatus`: one output pointer; the wrapper
  copies exactly three 32-bit words (12 bytes). The probe surrounds those
  words with 32-bit guards and logs the words as opaque values.
- `sceSystemServiceIsAppSuspended`: the entry forwards its first argument
  (app ID in EDI) and second argument (output pointer in RSI) to its helper.
  The helper writes exactly one byte through the output pointer. The probe
  therefore uses a `uint8_t` output with guards and calls it only when
  `GetAppIdOfBigApp` returns a `0x60000000`-family ID. This is distinct from
  `sceLncUtilIsAppSuspended`, whose OOSDK ABI uses a 32-bit compatibility bool.

The runtime Dlsym addresses reported by the v5 console run cross-check the
file's code layout: `GetAppStatus` resolves to the wrapper at file VA `0x46d0`,
`GetAppFocusedAppStatus` to `0x4860`, and `IsAppSuspended` to `0x4930` under
the same load bias. `GetStatus` remains Dlsym-only because of the earlier guard
corruption. Other unknown optional lifecycle APIs remain Dlsym-only.

Build v6 separately:

```sh
make ps4-safe-observer-v6-check \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
make ps4-safe-observer-v6 \
  PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain \
  PS4_PAYLOAD_SDK="$PWD/.tools/ps4-payload-sdk"
```

Output: `build/ps4/KairoPad_SafeObserver_v6.elf`. Log: `/data/KairoPad_SafeObserver_v6.log`. Run the same 180-second HOME/game/Quick Menu/close sequence. Inspect `focus=[...]` only when `focus_valid=Y`. Inspect `suspend=..` only when `suspend_output_check=Y` (call made, public return code zero, all guards intact, and value 0 or 1). This does not distinguish an inner-query error from a not-suspended value of zero. The three focused-status words are intentionally not assigned meanings in advance.

This remains a diagnostic probe: it does not create a Virtual DS4 or use KairoPad IPC. A successful build does not replace the required live guard and return-code review on the target.

## Research appendix: Safe Observer v7 – transition-only focused-app sampling (FW 14.00)

v7 is a separate diagnostic ELF. It leaves the v5 and v6 sources, targets, and
outputs untouched. It samples only these three SystemService exports:

- `sceSystemServiceGetAppIdOfBigApp` for the current Big-App ID.
- `sceSystemServiceGetAppStatus` with its observed, guard-protected 12-byte
  output as a raw comparison signal. Its three words remain opaque.
- `sceSystemServiceGetAppFocusedAppStatus` with the FW 14.00 wrapper's
  12-byte output protected by before/after guards. Its three words also remain
  opaque.

The extra `sceSystemServiceIsAppSuspended` query from v6 is not resolved or
called in v7. Its zero output could also represent an inner-request error and
therefore was not a dependable semantic signal. `GetStatus` is neither
resolved nor called. No LncUtil, KairoPad IPC, Virtual DS4, kernel patch,
credential change, or process-context change is used.

The probe logs one `INITIAL` observation, then emits a `STATE_CHANGE` record
only when the Big-App ID, raw `GetAppStatus` result/guard, or raw focused-status
result/guard changes. The field `focus_word0_eq_big` is only an exact equality
comparison between the first focused-status word and the Big-App ID when both
are available. It is a candidate correlation signal, not a decoded or
confirmed status meaning. The full three-word tuple and guard/return status
remain in every event record.

Build v7 separately:

```sh
make ps4-safe-observer-v7-check \
  PS4_TOOLCHAIN=$HOME/ps4dev/OpenOrbis/PS4Toolchain
make ps4-safe-observer-v7 \
  PS4_TOOLCHAIN=$HOME/ps4dev/OpenOrbis/PS4Toolchain \
  PS4_PAYLOAD_SDK="$PWD/.tools/ps4-payload-sdk"
```

Output: `build/ps4/KairoPad_SafeObserver_v7.elf`. Log:
`/data/KairoPad_SafeObserver_v7.log`.

For a comparable 180-second run, use HOME idle, launch the game, go HOME
without closing the game, return to the game, open Quick Menu, close Quick Menu,
and finally close the game. Keep each phase about 20 seconds; note the sample
number shown in the transition records when each action is performed. v7 is
still diagnostic only: a successful build or a matching first word does not
by itself establish the lifecycle semantics needed by the main KairoPad state
machine.

## Research appendix: Safe Runtime and LNC ABI probe (FW 14.00)

The bounded LNC probe was built with the custom Safe CRT/RTLD and its ELF passed
static structure checks, but its PS4 run stopped before sampling. UserService
returned `0x80960003` (already initialized); the optional standalone
`libSceLncUtil.sprx` could not be loaded (`0x80020002`); and
`sceLncUtilInitialize` was not available as a direct Dlsym export from
SystemService (`0x80020003`). No app-state-changing API, IPC, or Virtual DS4 call
was made.

The production observer no longer depends on LNC or UserService. It uses only
the two SystemService APIs exercised by ObserverProbe v6/v7. Keep the LNC probe
as an isolated research artifact. Do not use private offset-based LNC function
pointers without exact FW-specific disassembly, ABI verification, and a
separate safety review. This LNC probe is not part of the production runtime. The integrated Safe payload was subsequently used in the maintainer-reported four-hour GTA V test recorded in [`GAME_COMPATIBILITY.md`](GAME_COMPATIBILITY.md); additional lifecycle edge-case testing remains open.

See [SAFE_RUNTIME_LNC_PROBE.md](SAFE_RUNTIME_LNC_PROBE.md) for the probe design
and recorded PS4 result.
