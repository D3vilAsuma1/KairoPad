# Third-party components and acknowledgements

KairoPad does not redistribute proprietary Sony SDKs or system libraries.
Build-time SDKs are external dependencies and retain their upstream terms.

## OpenOrbis PS4 Toolchain

- Source: https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain
- Used for: PS4 headers, import stub libraries, PRX link script, `create-fself`,
  and target compilation.
- License: see the upstream OpenOrbis repository. The toolchain is not copied
  into this repository.

## GoldHEN Plugin SDK

- Used for: GoldHEN plugin CRT and headers needed to build the input bridge PRX.
- License: see the upstream GoldHEN SDK. It is not copied into this repository.

## ps4-payload-dev/sdk (`ps4-payload-sdk`)

- Source: https://github.com/ps4-payload-dev/sdk
- License: **GPL-3.0**.
- Used by the legacy `make ps4-payload` reference build for its CRT objects
  (`crt.c`, `klog.c`, `kernel.c`, `rtld.c`, `patch.c`, `mdbg.c`, `nid.c`) and
  linker script (`host/elf_x86_64.x`). The SDK itself is not vendored here; the
  build script expects it at `.tools/ps4-payload-sdk` or at the path supplied
  through `PS4_PAYLOAD_SDK`.
- The current `make ps4-safe-payload` path uses KairoPad's restricted
  `safe_crt.c` / `safe_rtld.c` implementation and excludes the SDK CRT kernel,
  RTLD and patch objects. It still uses external SDK build inputs such as the
  linker script and headers. Do not assume the licence outcome for a built ELF:
  review the exact SDK version and applicable terms before redistributing any
  payload binary. KairoPad's original source files remain MIT-licensed.

## PS4-AnyController Klog support files

- Source project: https://github.com/PS4-AnyController/PS4-AnyController
- Upstream license: MIT; the complete upstream `LICENSE` and `NOTICE` are
  preserved in `third_party/PS4-AnyController/`.
- Vendored files: `ps4/payload/xcp_klog_watch.c`, `ps4/payload/xcp_log.c`,
  `ps4/include/xcp_klog_watch.h`, `ps4/include/xcp_log.h`,
  `core/src/klog_line.c`, `core/include/xcp/klog_line.h`, and
  `tools/elf_exports.py`.
- Used for: reading GoldHEN's TCP kernel-log server (or `/dev/klog` fallback)
  to identify the virtual-pad DeviceId emitted after `scePadVirtualDeviceAddDevice`,
  plus payload logging and import-stub generation. The local payload adapter and
  KairoPad IPC/mapping code are separate KairoPad implementations.
- Required attribution: retain both `LICENSE` and `NOTICE` when redistributing
  these files or derived binaries.

## Other projects studied for behaviour only

The D3vilPS4 source archive also records prior research into
`MoHadiShibli/Control4Free`, `seregonwar/SplashDown`, and `vld439/anypad-ps4`.
Those projects' lifecycle, VDA and compatibility behaviour may inform tests,
but their GPL-licensed source files are not copied into KairoPad. Preserve the
separate source and licence boundaries.

## Zig and host tools

Host builds use the system C11 compiler and Make. Optional tools such as Python,
Clang/LLVM and `llvm-readelf` are used by the PS4 payload build script; none are
part of the shipped runtime.
