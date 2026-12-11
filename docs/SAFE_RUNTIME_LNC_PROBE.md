> **Historical research note:** this file documents an isolated LNC probe, not the current runtime path. The production observer does not depend on LNC. The maintainer later reported a four-hour stable GTA V (PS4) gameplay test with the integrated KairoPad build; see [`GAME_COMPATIBILITY.md`](GAME_COMPATIBILITY.md). Do not interpret the probe-specific instructions below as the current KairoPad deployment procedure.

# Safe Runtime and LNC ABI probe (PS4 FW 14.00)

## Target result (PS4 Slim FW 14.00, 2026-12-07)

The Safe LNC probe ELF built successfully and passed static ELF review, but
the target run failed closed before sampling:

- `sceUserServiceInitialize(priority=0x2BC)` returned `0x80960003`, which is
  the UserService already-initialized result. This is not a fatal initialization
  error; the probe correctly did not claim ownership or terminate the service.
- `/system/common/lib/libSceLncUtil.sprx` and the module-name fallback both
  returned `0x80020002`; no standalone LncUtil module was loadable at those
  names/paths.
- `sceLncUtilInitialize` Dlsym from SystemService returned `0x80020003` with a
  null address. No LNC initialization or app-state query ran.
- The probe did not sample and did not call any app-state-changing API, IPC, or
  Virtual DS4 operation.

The production lifecycle observer therefore does not depend on LNC. It uses
only `sceSystemServiceGetAppIdOfBigApp` and
`sceSystemServiceGetAppFocusedAppStatus`, which were already observed on FW
14.00 in Safe Observer v6/v7. Do not replace these with undocumented
offset-derived LNC entry points as part of this probe.

## Status and scope

This document is an archival record of the LNC experiment, not a deployment
instruction. `KairoPad_LncObserverProbe.elf` was built with the custom Safe
CRT/RTLD and run once on the user's PS4 Slim FW 14.00. It failed closed before
sampling, as recorded above. The probe source/build target is retained for
reproducibility, but there is no reason to rerun it without a new, independently
validated export or module-loading hypothesis.

The production payload observer instead uses the two target-observed
SystemService exports and does not initialize UserService or LNC. After this
probe was archived, the maintainer reported a four-hour stable GTA V (PS4)
gameplay session using the integrated Safe payload. That result is recorded in
`GAME_COMPATIBILITY.md`; it does not mean every HOME/Quick Menu, suspend/resume,
or shutdown edge case has been exhaustively tested. The legacy SDK-CRT
`KairoPad_VirtualDS4.elf` remains a reference artifact and must not be deployed.

## Why a separate safe runtime

The upstream `ps4-payload-sdk` startup CRT includes `kernel.c`, `rtld.c` and
`patch.c` in its initialization chain. Those files initialize kernel address
state, resolve imports with kernel-specific fallback logic, adjust process
root/jail/prison context, and apply firmware-specific kernel patches. KairoPad's
Safe Runtime deliberately excludes those objects and uses `safe_crt.c`,
`safe_rtld.c`, and `safe_log.c` instead.

The Safe Runtime has a restricted dependency/relocation surface:

- Only `libkernel.sprx` and `libSceLibcInternal.sprx` are allowed as ELF
  `DT_NEEDED` dependencies.
- Imports are resolved through the regular Dlsym syscall path; no kernel-symbol
  table fallback is used.
- The loader rejects unknown dependencies, unresolved strong symbols,
  unsupported relocation types, malformed dynamic metadata, and writes outside
  the explicitly bounded RW LOAD segments.
- Text is linked RX, not W+X. Metadata/data are separate RW LOAD ranges.
- The SDK `__kernel_init`, `__rtld_init`, and `__patch_init` routines are not
  linked or called.

This reduces the startup surface; it does not prove that every module load or
Sony API is available from every process context. The SystemService focus APIs
were subsequently exercised by the separate v6/v7 probes on FW 14.00.

## LNC probe behavior

The archived probe used the custom Safe CRT/RTLD and attempted the following sequence:

1. Load `/system/common/lib/libSceSystemService.sprx` and
   `/system/common/lib/libSceUserService.sprx` directly with
   `sceKernelLoadStartModule`.
2. Resolve `sceSystemServiceGetAppIdOfBigApp` and
   `sceUserServiceInitialize`. Initialize UserService with priority `0x2BC`;
   `0x80960003` is treated as already initialized.
3. After UserService initialization, attempt to load
   `/system/common/lib/libSceLncUtil.sprx` as an optional fallback. Failure to
   load this separate module is logged but is not fatal; each LNC export is
   searched in SystemService first and then in that optional module. The probe
   log reveals which module actually supplies each export.
4. Resolve `sceLncUtilInitialize` (required for LNC queries), plus optional
   `sceLncUtilGetAppTitleId`, `sceLncUtilGetAppId`, and
   `sceLncUtilIsAppLaunched`, searching SystemService first and the optional
   LncUtil module second.
5. Initialize LNC and sample once per second for 180 seconds.

When a valid Big-App ID is present, `GetAppTitleId` is called only if its export
resolved. Its `char *` output is placed in a 64-byte buffer with four 32-bit
guards before and after it. The result is accepted only when the guards remain
intact and a NUL-terminated Title ID containing only `A-Z`, `0-9`, and `_` is
present within the buffer.

With a valid Title ID, `GetAppId` is called only when its export resolved. The
probe also records whether `sceLncUtilIsAppLaunched` can be resolved, but it does
not invoke that candidate: the public OOSDK wrapper defines an `IsAppLaunched`
helper using `GetAppId`, which does not establish that a native FW 14.00 export
with a known ABI exists. Avoiding that call keeps this probe limited to the two
LNC query signatures supported by PS4 homebrew usage (`GetAppTitleId` and
`GetAppId`). The log records raw return codes, title-buffer guard status, and
the `GetAppId` versus Big-App-ID comparison. No semantic meaning is assumed
until target observations establish it.

On the actual FW 14.00 run, `sceLncUtilInitialize` could not be resolved and
the probe failed closed before sampling. It does not derive a function pointer
from a hard-coded offset in SystemService. The probe is retained as a record of
that experiment, not a production dependency.

The probe does **not** call app launch, kill, suspend, resume, controller-focus,
`IsAppSuspended`, KairoPad IPC, or Virtual DS4 APIs. In the actual FW 14.00
run, only module loading, UserService initialization (which reported
already-initialized), and diagnostic logging occurred; LNC initialization and
all app-state queries were skipped.

## Build on the development PC

From the KairoPad repository root:

```sh
make clean
make test

make ps4-safe-lnc-observer-check \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  PS4_PAYLOAD_SDK="$PWD/.tools/ps4-payload-sdk"

make ps4-safe-lnc-observer \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  PS4_PAYLOAD_SDK="$PWD/.tools/ps4-payload-sdk"
```

The compile-check compiles sources only. The build target links
`build/ps4/KairoPad_LncObserverProbe.elf` and performs structural checks for
PIE/DYN, the entry points, three bounded PT_LOAD segments, no W+X, exactly two
allowed DT_NEEDED libraries, supported relocation types, and no forbidden SDK
kernel/CRT symbols.

Keep the original `KairoPad_VirtualDS4.elf` untouched. Do not build, transfer, or
run `KairoPad_VirtualDS4_Safe.elf` as the next test. The next target test is only
the bounded LNC probe.

## PS4 test sequence

After the target build and ELF review pass, run the LNC probe from the GoldHEN
Payload Loader. Its log is:

```text
/data/KairoPad_LncObserverProbe.log
```

Use these phases for roughly 20 seconds each: HOME idle, launch a game, HOME
with the game still suspended/backgrounded, return to the game, open Quick Menu,
close Quick Menu, and fully close the game. A 180-second run leaves extra time
for startup/shutdown and stable samples.

Expected useful evidence:

- This was the intended evidence, but the target probe stopped before sampling
  because `sceLncUtilInitialize` was not available as a direct Dlsym export.
- `GetAppTitleId` and `GetAppId` were not called and have no FW 14.00 result
  from this probe.
- Whether the `sceLncUtilIsAppLaunched` symbol is exported (Dlsym only; it is
  not called by this probe).
- The outputs are compared across game, HOME, Quick Menu, and fully-closed
  phases. No no-app/error return value is treated as proof of closure until its
  behavior is supported by repeated target observations.

The current Safe Virtual DS4 adapter deliberately does not use a raw
`IsAppLaunched` export. It treats a valid Big-App ID from `GetAppId` as positive
presence evidence. A negative/non-Big-App result remains `UNKNOWN`, not
`CLOSED`, until the probe has confirmed the exact FW 14.00 no-app sentinel and
error behavior. This is fail-closed: it can leave the session neutral and
require the manual stop file rather than falsely terminating an active game.

The current production lifecycle instead uses the two validated SystemService
queries and requires three consecutive no-Big-App/System-UI observations before
stopping. The `ps4-safe-payload-check`/`ps4-safe-payload` targets are separate
and do not make the old SDK-CRT ELF safe to deploy.
