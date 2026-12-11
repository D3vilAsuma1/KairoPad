# KairoPad Safe Observer v6 – SystemService ABI evidence

## Input binary

- File: `libSceSystemService.sprx` supplied from the user's PS4 FW 14.00 system path
- SHA256: `8da1f5400e229ba5e58949c5be47d92387b45daacadb61c0b179ca40eaefa166`
- ELF type: Sony `ET_SCE_DYNAMIC`, x86-64
- Executable `PT_LOAD`: VMA starts at `0x0`; file offset `0x4000`

## Runtime-to-file mapping cross-check

The v5 console Dlsym log provided these addresses:

| API | Dlsym address | File VA | Binary evidence |
|---|---:|---:|---|
| `sceSystemServiceGetAppStatus` | `0x80c5c06d0` | `0x46d0` | Wrapper references the literal diagnostic string `sceSystemServiceGetAppStatus` and copies three 32-bit words to its caller's pointer. |
| `sceSystemServiceGetAppFocusedAppStatus` | `0x80c5c0860` | `0x4860` | Wrapper references the matching diagnostic string and copies three 32-bit words to its caller's pointer. |
| `sceSystemServiceIsAppSuspended` | `0x80c5c0930` | `0x4930` | Thin wrapper forwards incoming argument registers to helper at `0x5e90`. |

All three imply the same load bias: `0x80c5bc000`. This independently anchors the `IsAppSuspended` entry against the two wrappers whose diagnostic strings are embedded in the binary.

## `GetAppFocusedAppStatus`

At file VA `0x4860`, the wrapper checks RDI for null. For a non-null pointer it calls helper `0x5b30`, then copies dwords from local offsets `-0x28`, `-0x24`, and `-0x20` to caller offsets `0`, `4`, and `8`. Thus this wrapper writes 12 bytes through one output pointer. A null pointer returns `0x80940005`. Its successful output contents are not yet semantically decoded; v6 logs all three words unchanged.

Prototype used by v6:

```c
typedef int32_t (*KpGetFocusedAppStatusFn)(void *status_out);
```

## `IsAppSuspended`

At file VA `0x4930`, the public wrapper calls helper `0x5e90` without changing RDI or RSI, so the two incoming argument registers are forwarded. The helper:

1. tests RSI and returns `0x80940005` if the output pointer is null;
2. copies EDI to a working register and RSI to the saved output pointer;
3. performs its internal status request;
4. reads one byte from its response, masks it with `1`, and stores AL through the saved pointer with `mov %al,(%rbx)`.

The entry wrapper maps helper result `0x80940004` to `0x80a10009`; otherwise it returns the helper result. The observed write width is exactly one byte. v6 therefore passes a `uint8_t *` surrounded by canary bytes, not an `int32_t *`.

Prototype used by v6:

```c
typedef int32_t (*KpIsAppSuspendedFn)(int32_t app_id,
                                      uint8_t *suspended_out);
```

This is the SystemService function, not `sceLncUtilIsAppSuspended`; the latter has a different ABI in the OpenOrbis LNC declarations. v6 supplies only a current Big App ID in the `0x60000000` family and skips the call when no such ID is available.

## Safety boundaries

- Existing v5 Safe Observer source is not modified.
- `GetStatus` remains Dlsym-only; it is not called.
- `GetAppFocusedAppStatus` is guarded with a 12-byte output window and before/after guards. The probe marks the output usable only when the call was made, the return code is zero, and all guards remain intact (`focus_valid=Y`).
- `IsAppSuspended` is guarded with a one-byte output and before/after plus adjacent-byte sentinels. The probe sets `suspend_output_check=Y` only when the call was made, the public return code is zero, every guard is intact, and the returned byte is exactly `0` or `1`. This checks the ABI/output shape only; the helper's inner-request error path can also produce zero.
- Return codes and raw data are logged; the focused-status words are not assigned undocumented meanings.
- No LncUtil calls, KairoPad UDP IPC, Virtual DS4, kernel patching, privilege changes, or process-context changes are added.

## Validation status

- Source compiles with host Clang 17 against minimal Orbis declaration stubs and strict warnings.
- The complete OpenOrbis/clang-21/ld.lld-21 target build is expected to be run on the user's WSL environment using `make ps4-safe-observer-v6-check` and `make ps4-safe-observer-v6`.
- No v6 PS4 runtime test has been performed yet. The call behaviour, output guards, and return values must be confirmed from `/data/KairoPad_SafeObserver_v6.log` before using these observations in KairoPad's lifecycle logic. In particular, inspect `suspend=` only when `suspend_output_check=Y`, but do not infer “not suspended” from `00` alone because an inner-request error can also produce zero. Focused-status output remains raw until its fields are independently identified, and is only considered available when `focus_valid=Y`.
