#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OO="${OO_PS4_TOOLCHAIN:-${PS4_TOOLCHAIN:-${HOME}/ps4dev/OpenOrbis/PS4Toolchain}}"
SDK="${PS4_PAYLOAD_SDK:-$ROOT/.tools/ps4-payload-sdk}"
REF="$ROOT/third_party/PS4-AnyController"
CLANG="${CLANG:-clang-21}"
LLD="${LLD:-ld.lld-21}"
PYTHON="${PYTHON:-python3}"
READELF="${READELF:-llvm-readelf-21}"
MODE="${1:-}"

case "$MODE" in
  ""|--check|--observer-probe|--observer-probe-check|--safe-observer|--safe-observer-check|--safe-observer-v6|--safe-observer-v6-check|--safe-observer-v7|--safe-observer-v7-check|--safe-lnc-observer|--safe-lnc-observer-check|--safe-payload|--safe-payload-check) ;;
  *) printf 'ERROR: unknown build mode: %s\n' "$MODE" >&2; exit 2 ;;
esac

IS_PROBE=0
IS_SAFE_OBSERVER=0
IS_SAFE_OBSERVER_V6=0
IS_SAFE_OBSERVER_V7=0
IS_SAFE_LNC_OBSERVER=0
IS_SAFE_PAYLOAD=0
IS_SAFE_RUNTIME=0
if [ "$MODE" = "--observer-probe" ] || [ "$MODE" = "--observer-probe-check" ]; then
  IS_PROBE=1
  OUTDIR="$ROOT/build/ps4_observer_probe"
  OUT="$ROOT/build/ps4/KairoPad_ObserverProbe.elf"
  LOG_PATH="/data/KairoPad_ObserverProbe.log"
elif [ "$MODE" = "--safe-observer" ] || [ "$MODE" = "--safe-observer-check" ]; then
  IS_PROBE=1
  IS_SAFE_OBSERVER=1
  IS_SAFE_RUNTIME=1
  OUTDIR="$ROOT/build/ps4_safe_observer"
  OUT="$ROOT/build/ps4/KairoPad_SafeObserver.elf"
  LOG_PATH="/data/KairoPad_SafeObserver.log"
elif [ "$MODE" = "--safe-observer-v6" ] || [ "$MODE" = "--safe-observer-v6-check" ]; then
  IS_PROBE=1
  IS_SAFE_OBSERVER=1
  IS_SAFE_RUNTIME=1
  IS_SAFE_OBSERVER_V6=1
  OUTDIR="$ROOT/build/ps4_safe_observer_v6"
  OUT="$ROOT/build/ps4/KairoPad_SafeObserver_v6.elf"
  LOG_PATH="/data/KairoPad_SafeObserver_v6.log"
elif [ "$MODE" = "--safe-observer-v7" ] || [ "$MODE" = "--safe-observer-v7-check" ]; then
  IS_PROBE=1
  IS_SAFE_OBSERVER=1
  IS_SAFE_RUNTIME=1
  IS_SAFE_OBSERVER_V7=1
  OUTDIR="$ROOT/build/ps4_safe_observer_v7"
  OUT="$ROOT/build/ps4/KairoPad_SafeObserver_v7.elf"
  LOG_PATH="/data/KairoPad_SafeObserver_v7.log"
elif [ "$MODE" = "--safe-lnc-observer" ] || [ "$MODE" = "--safe-lnc-observer-check" ]; then
  IS_PROBE=1
  IS_SAFE_RUNTIME=1
  IS_SAFE_LNC_OBSERVER=1
  OUTDIR="$ROOT/build/ps4_safe_lnc_observer"
  OUT="$ROOT/build/ps4/KairoPad_LncObserverProbe.elf"
  LOG_PATH="/data/KairoPad_LncObserverProbe.log"
elif [ "$MODE" = "--safe-payload" ] || [ "$MODE" = "--safe-payload-check" ]; then
  IS_SAFE_PAYLOAD=1
  IS_SAFE_RUNTIME=1
  OUTDIR="$ROOT/build/ps4_safe_payload"
  OUT="$ROOT/build/ps4/KairoPad_VirtualDS4_Safe.elf"
  LOG_PATH="/data/KairoPad_Payload_Safe.log"
else
  OUTDIR="$ROOT/build/ps4_payload"
  OUT="$ROOT/build/ps4/KairoPad_VirtualDS4.elf"
  LOG_PATH="/data/KairoPad_Payload.log"
fi
OBJ="$OUTDIR/obj"
CRT_DIR="$OBJ/crt"
STUB_DIR="$OUTDIR/sprx-stubs"
SAFE_LINKER_SCRIPT="$OUTDIR/kairopad_safe_runtime.ld"

say() { printf '\n===== %s =====\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 2; }

[ -f "$OO/include/orbis/libkernel.h" ] || die "OpenOrbis libkernel.h missing: $OO/include/orbis/libkernel.h"
[ -f "$OO/include/orbis/Sysmodule.h" ] || die "OpenOrbis Sysmodule.h missing: $OO/include/orbis/Sysmodule.h"
command -v "$CLANG" >/dev/null 2>&1 || die "compiler not found: $CLANG"
command -v "$PYTHON" >/dev/null 2>&1 || die "python not found: $PYTHON"

if [ "$MODE" != "--check" ] && [ "$MODE" != "--observer-probe-check" ] && [ "$MODE" != "--safe-observer-check" ] && [ "$MODE" != "--safe-observer-v6-check" ] && [ "$MODE" != "--safe-observer-v7-check" ] && [ "$MODE" != "--safe-lnc-observer-check" ] && [ "$MODE" != "--safe-payload-check" ]; then
  if [ "$IS_SAFE_RUNTIME" -eq 0 ]; then
    [ -f "$SDK/crt/crt.c" ] || die "ps4-payload-sdk CRT missing: $SDK/crt/crt.c (set PS4_PAYLOAD_SDK=/path/to/ps4-payload-sdk)"
  fi
  [ -f "$SDK/host/elf_x86_64.x" ] || die "payload linker script missing: $SDK/host/elf_x86_64.x"
  [ -f "$REF/tools/elf_exports.py" ] || die "ELF export helper missing: $REF/tools/elf_exports.py"
  command -v "$LLD" >/dev/null 2>&1 || die "linker not found: $LLD"
fi

# Isolate the probe's object directory from the real payload. This prevents
# stale main/VPAD objects from accidentally being pulled into a probe ELF.
rm -rf "$OUTDIR"
rm -f "$OUT"
mkdir -p "$OBJ" "$CRT_DIR" "$STUB_DIR" "$(dirname "$OUT")"

INCLUDES=(
  -I"$ROOT/include"
  -I"$REF/ps4/include"
  -I"$REF/core/include"
  -isystem "$OO/include"
  -isystem "$OO/include/orbis/_types"
)
DEFS=(
  -D__ORBIS__=1
  -D__PS4__=1
  -D__FINAL__=1
  -D__USE_PRINTF__=1
  -DKP_PAYLOAD_BUILD=1
  -DXCP_PAYLOAD=1
  "-DXCP_PAYLOAD_LOG_PATH=\"$LOG_PATH\""
)
if [ "$IS_SAFE_OBSERVER" -eq 1 ]; then
  DEFS+=( -DKP_SAFE_OBSERVER=1 )
fi
if [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
  DEFS+=( -DKP_SAFE_PAYLOAD=1 )
fi
COMMON_CFLAGS=(
  --target=x86_64-freestanding
  -march=btver2 -mtune=btver2
  -fshort-wchar -fno-sanitize=all -fPIC -fno-plt
  -ffunction-sections -fdata-sections
  -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion
  -Wno-unused-parameter -Wno-macro-redefined
  -isysroot "$OO"
)

if [ "$IS_SAFE_OBSERVER" -eq 1 ] || [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
  if [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
    PROBE_SOURCE="$ROOT/src/platform/ps4/payload/observer_lnc_probe.c"
  elif [ "$IS_SAFE_OBSERVER_V7" -eq 1 ]; then
    PROBE_SOURCE="$ROOT/src/platform/ps4/payload/observer_probe_v7.c"
  elif [ "$IS_SAFE_OBSERVER_V6" -eq 1 ]; then
    PROBE_SOURCE="$ROOT/src/platform/ps4/payload/observer_probe_v6.c"
  else
    PROBE_SOURCE="$ROOT/src/platform/ps4/payload/observer_probe.c"
  fi
  SOURCES=(
    "$ROOT/src/platform/ps4/payload/safe_crt.c"
    "$ROOT/src/platform/ps4/payload/safe_rtld.c"
    "$ROOT/src/platform/ps4/payload/safe_log.c"
    "$PROBE_SOURCE"
    "$REF/ps4/payload/xcp_log.c"
  )
elif [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
  SOURCES=(
    "$ROOT/src/platform/ps4/payload/safe_crt.c"
    "$ROOT/src/platform/ps4/payload/safe_rtld.c"
    "$ROOT/src/platform/ps4/payload/safe_log.c"
    "$ROOT/src/platform/ps4/payload/main.c"
    "$ROOT/src/platform/ps4/payload/app_observer.c"
    "$ROOT/src/platform/ps4/payload/ipc_receiver.c"
    "$ROOT/src/platform/ps4/payload/virtual_ds4.c"
    "$ROOT/src/core/lifecycle.c"
    "$ROOT/src/core/ipc.c"
    "$REF/ps4/payload/xcp_klog_watch.c"
    "$REF/core/src/klog_line.c"
    "$REF/ps4/payload/xcp_log.c"
  )
elif [ "$IS_PROBE" -eq 1 ]; then
  SOURCES=(
    "$ROOT/src/platform/ps4/payload/observer_probe.c"
    "$REF/ps4/payload/xcp_log.c"
  )
else
  SOURCES=(
    "$ROOT/src/platform/ps4/payload/main.c"
    "$ROOT/src/platform/ps4/payload/app_observer.c"
    "$ROOT/src/platform/ps4/payload/ipc_receiver.c"
    "$ROOT/src/platform/ps4/payload/virtual_ds4.c"
    "$ROOT/src/core/lifecycle.c"
    "$ROOT/src/core/ipc.c"
    "$REF/ps4/payload/xcp_klog_watch.c"
    "$REF/core/src/klog_line.c"
    "$REF/ps4/payload/xcp_log.c"
  )
fi

if [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
  say "Compiling KairoPad Safe Virtual DS4 payload sources with $CLANG"
elif [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
  say "Compiling KairoPad Safe LNC Observer sources with $CLANG"
elif [ "$IS_SAFE_OBSERVER_V7" -eq 1 ]; then
  say "Compiling KairoPad Safe Observer v7 sources with $CLANG"
elif [ "$IS_SAFE_OBSERVER_V6" -eq 1 ]; then
  say "Compiling KairoPad Safe Observer v6 sources with $CLANG"
elif [ "$IS_SAFE_OBSERVER" -eq 1 ]; then
  say "Compiling KairoPad Safe Observer sources with $CLANG"
elif [ "$IS_PROBE" -eq 1 ]; then
  say "Compiling KairoPad ObserverProbe sources with $CLANG"
else
  say "Compiling KairoPad payload sources with $CLANG"
fi
index=0
for src in "${SOURCES[@]}"; do
  obj="$OBJ/$(printf '%02d' "$index")_$(basename "${src%.c}").o"
  printf 'CC %s\n' "${src#$ROOT/}"
  if [ "$IS_SAFE_RUNTIME" -eq 1 ]; then
    "$CLANG" "${COMMON_CFLAGS[@]}" -ffreestanding -fno-builtin \
      -fno-stack-protector -std=gnu11 "${INCLUDES[@]}" \
      "${DEFS[@]}" -c "$src" -o "$obj"
  else
    "$CLANG" "${COMMON_CFLAGS[@]}" -std=gnu11 "${INCLUDES[@]}" \
      "${DEFS[@]}" -c "$src" -o "$obj"
  fi
  index=$((index + 1))
done

if [ "$MODE" = "--check" ] || [ "$MODE" = "--observer-probe-check" ] || [ "$MODE" = "--safe-observer-check" ] || [ "$MODE" = "--safe-observer-v6-check" ] || [ "$MODE" = "--safe-observer-v7-check" ] || [ "$MODE" = "--safe-lnc-observer-check" ] || [ "$MODE" = "--safe-payload-check" ]; then
  if [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
    say "Safe Virtual DS4 payload source compile check passed (custom CRT/RTLD; no SDK CRT or ELF linked)"
  elif [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
    say "Safe LNC Observer source compile check passed (custom CRT/RTLD; no SDK CRT or ELF linked)"
  elif [ "$IS_SAFE_OBSERVER_V7" -eq 1 ]; then
    say "Safe Observer v7 source compile check passed (custom CRT/RTLD; no ELF linked)"
  elif [ "$IS_SAFE_OBSERVER_V6" -eq 1 ]; then
    say "Safe Observer v6 source compile check passed (custom CRT/RTLD; no ELF linked)"
  elif [ "$IS_SAFE_OBSERVER" -eq 1 ]; then
    say "Safe Observer source compile check passed (custom CRT/RTLD; no ELF linked)"
  elif [ "$IS_PROBE" -eq 1 ]; then
    say "ObserverProbe source compile check passed (no CRT or ELF linked)"
  else
    say "Payload source compile check passed (no CRT or ELF linked)"
  fi
  exit 0
fi

CRT_PARTS=()
if [ "$IS_SAFE_RUNTIME" -eq 0 ]; then
  CRT_SRC=(crt.c klog.c kernel.c rtld.c patch.c mdbg.c nid.c)
  say "Compiling ps4-payload-sdk CRT with $CLANG"
  for src in "${CRT_SRC[@]}"; do
    printf 'CRT %s\n' "$src"
    "$CLANG" --target=x86_64-freestanding -ffreestanding -fno-builtin \
      -nostdlib -fPIC -fno-plt -fno-stack-protector -O1 -std=gnu11 \
      -fshort-wchar -I"$SDK/crt" -I"$SDK/include" \
      -I"$SDK/include/freebsd-9.3" -c "$SDK/crt/$src" \
      -o "$CRT_DIR/${src%.c}.o"
    CRT_PARTS+=("$CRT_DIR/${src%.c}.o")
  done
  "$LLD" -m elf_x86_64 -r -o "$CRT_DIR/crt1.o" "${CRT_PARTS[@]}"
fi

say "Creating SPRX-named link stubs"
if [ "$IS_SAFE_RUNTIME" -eq 1 ]; then
  LIBS=(libkernel libSceLibcInternal)
else
  LIBS=(libkernel libSceLibcInternal libSceSysmodule)
fi
STUB_ARGS=()
for lib in "${LIBS[@]}"; do
  src="$OO/lib/$lib.so"
  [ -f "$src" ] || die "OpenOrbis stub missing: $src"
  soname="$lib.sprx"
  "$PYTHON" "$REF/tools/elf_exports.py" --asm "$src" > "$STUB_DIR/$soname.s"
  "$CLANG" --target=x86_64-freestanding -fno-builtin -fPIC \
    -c "$STUB_DIR/$soname.s" -o "$STUB_DIR/$soname.o"
  "$LLD" -m elf_x86_64 -shared -soname "$soname" \
    -o "$STUB_DIR/$soname" "$STUB_DIR/$soname.o"
  STUB_ARGS+=("$STUB_DIR/$soname")
done

if [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
  say "Linking KairoPad_VirtualDS4_Safe.elf (custom CRT/RTLD; SDK CRT excluded)"
elif [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
  say "Linking KairoPad_LncObserverProbe.elf (custom CRT/RTLD; SDK CRT excluded)"
elif [ "$IS_SAFE_OBSERVER_V7" -eq 1 ]; then
  say "Linking KairoPad_SafeObserver_v7.elf (custom CRT/RTLD; SDK CRT excluded)"
elif [ "$IS_SAFE_OBSERVER_V6" -eq 1 ]; then
  say "Linking KairoPad_SafeObserver_v6.elf (custom CRT/RTLD; SDK CRT excluded)"
elif [ "$IS_SAFE_OBSERVER" -eq 1 ]; then
  say "Linking KairoPad_SafeObserver.elf (custom CRT/RTLD; SDK CRT excluded)"
elif [ "$IS_PROBE" -eq 1 ]; then
  say "Linking KairoPad_ObserverProbe.elf"
else
  say "Linking KairoPad_VirtualDS4.elf"
fi
if [ "$IS_SAFE_RUNTIME" -eq 1 ]; then
  # The upstream payload linker script marks its text PT_LOAD as RWE.
  # The restricted Safe Runtime performs all dynamic relocations in separate
  # RW data segments, so derive a private script with RX text (PF_R | PF_X).
  # Keep the SDK file untouched and fail closed if its expected declaration
  # changes, rather than silently producing another writable-executable ELF.
  awk '
    /^[[:space:]]*ph_text[[:space:]]+PT_LOAD[[:space:]]+FLAGS[[:space:]]+\(0x7\);/ {
      sub(/0x7/, "0x5")
      changed++
    }
    /PROVIDE_HIDDEN[[:space:]]*\(__text_start[[:space:]]*=[[:space:]]*\.\);/ {
      print
      print "            PROVIDE_HIDDEN (__kp_text_start = .);"
      text_start++
      next
    }
    /^[[:space:]]*\.plt[[:space:]]*:[[:space:]]*\{.*\}/ {
      print
      print "        PROVIDE_HIDDEN (__kp_text_end = .);"
      text_end++
      next
    }
    /PROVIDE_HIDDEN[[:space:]]*\(__eh_frame_hdr_start[[:space:]]*=[[:space:]]*\.\);/ {
      print
      print "            PROVIDE_HIDDEN (__kp_meta_start = .);"
      meta_start++
      next
    }
    /^[[:space:]]*\}[[:space:]]*: ph_rodata : ph_dyn[[:space:]]*$/ {
      print
      print "        PROVIDE_HIDDEN (__kp_meta_end = .);"
      meta_end++
      next
    }
    /^[[:space:]]*\*\(\.data[[:space:]]+\.data\.\*\)/ {
      print "            PROVIDE_HIDDEN (__kp_data_start = .);"
      print
      data_start++
      next
    }
    /PROVIDE_HIDDEN[[:space:]]*\(__bss_end[[:space:]]*=[[:space:]]*\.\);/ {
      print
      print "        PROVIDE_HIDDEN (__kp_data_end = .);"
      data_end++
      next
    }
    { print }
    END {
      if (changed != 1 || text_start != 1 || text_end != 1 ||
          meta_start != 1 || meta_end != 1 ||
          data_start != 1 || data_end != 1) exit 1
    }
  ' "$SDK/host/elf_x86_64.x" > "$SAFE_LINKER_SCRIPT" ||
    die "could not derive RX-only Safe Runtime linker script with PT_LOAD bounds"

  "$LLD" -m elf_x86_64 -pie --gc-sections \
    -T "$SAFE_LINKER_SCRIPT" -e _start --eh-frame-hdr \
    -z max-page-size=0x4000 --no-as-needed \
    -o "$OUT" "$OBJ"/*.o "${STUB_ARGS[@]}"
else
  "$LLD" -m elf_x86_64 -pie --gc-sections \
    -T "$SDK/host/elf_x86_64.x" -e _start --eh-frame-hdr \
    -z max-page-size=0x4000 --no-as-needed \
    -o "$OUT" "$CRT_DIR/crt1.o" "$OBJ"/*.o "${STUB_ARGS[@]}"
fi

if ! command -v "$READELF" >/dev/null 2>&1; then
  READELF="llvm-readelf"
fi
command -v "$READELF" >/dev/null 2>&1 || die "llvm-readelf is required for verification"
HDR="$("$READELF" -h "$OUT")"
printf '%s\n' "$HDR" | grep -E 'Type:.*DYN' >/dev/null || die "payload is not PIE/DYN"
"$READELF" --symbols --wide "$OUT" | grep -E 'FUNC.*GLOBAL.*_start$' >/dev/null || die "_start missing"
"$READELF" --symbols --wide "$OUT" | grep -E 'FUNC.*GLOBAL.*main$' >/dev/null || die "main missing"
if [ "$IS_SAFE_RUNTIME" -eq 1 ]; then
  SAFE_SYMBOLS="$($READELF --symbols --wide "$OUT")"
  for symbol in __kp_text_start __kp_text_end __kp_meta_start __kp_meta_end __kp_data_start __kp_data_end; do
    printf '%s\n' "$SAFE_SYMBOLS" | grep -F "$symbol" >/dev/null ||
      die "Safe Runtime linker boundary symbol missing: $symbol"
  done
fi
DYNAMIC_INFO="$($READELF -d "$OUT")"
printf '%s\n' "$DYNAMIC_INFO" | grep -E 'libkernel.sprx' >/dev/null || die "libkernel.sprx DT_NEEDED missing"

if [ "$IS_SAFE_RUNTIME" -eq 1 ]; then
  printf '%s\n' "$DYNAMIC_INFO" | grep -E 'libSceLibcInternal.sprx' >/dev/null || die "libSceLibcInternal.sprx DT_NEEDED missing"
  if printf '%s\n' "$DYNAMIC_INFO" | grep -E 'libSceSysmodule.sprx' >/dev/null; then
    die "Safe Runtime must not depend on libSceSysmodule.sprx"
  fi
  NEEDED_COUNT="$(printf '%s\n' "$DYNAMIC_INFO" | grep -c '(NEEDED)' || true)"
  [ "$NEEDED_COUNT" -eq 2 ] || die "Safe RTLD requires exactly two DT_NEEDED libraries"
  printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(HASH\)' >/dev/null || die "DT_HASH missing (safe RTLD needs bounded dynsym count)"
  printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(SYMENT\)' >/dev/null || die "DT_SYMENT missing"
  printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(RELA\)' >/dev/null || die "DT_RELA missing"
  printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(RELAENT\)' >/dev/null || die "DT_RELAENT missing"
  if printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(TEXTREL\)' >/dev/null; then
    die "Safe RTLD refuses text relocations"
  fi
  if printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(INIT_ARRAYSZ\)[[:space:]]+0([[:space:]]|$)' >/dev/null &&
     printf '%s\n' "$DYNAMIC_INFO" | grep -E '\(FINI_ARRAYSZ\)[[:space:]]+0([[:space:]]|$)' >/dev/null; then
    :
  else
    die "Safe Runtime requires empty init/fini arrays until constructors are explicitly audited"
  fi
  RELOC_TYPES="$("$READELF" -r "$OUT" | grep -Eo 'R_X86_64_[A-Z0-9_]+' | sort -u || true)"
  while IFS= read -r relocation; do
    [ -z "$relocation" ] && continue
    case "$relocation" in
      R_X86_64_RELATIVE|R_X86_64_GLOB_DAT|R_X86_64_JUMP_SLOT|R_X86_64_JMP_SLOT|R_X86_64_64) ;;
      *) die "Safe RTLD does not support relocation: $relocation" ;;
    esac
  done <<< "$RELOC_TYPES"
  UNDEFINED_SYMBOLS="$("$READELF" --symbols --wide "$OUT" | awk '$7 == "UND" { print $8 }')"
  if [ "$IS_SAFE_OBSERVER" -eq 1 ] &&
     printf '%s\n' "$UNDEFINED_SYMBOLS" | grep -Fx "memset" >/dev/null; then
    die "Safe Observer bootstrap must not depend on unresolved memset before RTLD relocations"
  fi
  if printf '%s\n' "$UNDEFINED_SYMBOLS" | grep -E 'kernel_dynlib_dlsym|kernel_set_proc_rootdir|kernel_set_proc_jaildir|kernel_set_ucred_prison|__kernel_init|__rtld_init|__patch_init' >/dev/null; then
    die "forbidden SDK kernel/runtime symbol found in Safe Runtime"
  fi
  if ! "$READELF" -lW "$OUT" | awk '
    $1 == "LOAD" {
      loads++
      flags = ""
      for (i = 7; i < NF; ++i) {
        if ($i ~ /^[RWE]+$/) flags = flags $i
      }
      if (loads == 1) {
        if (flags !~ /R/ || flags !~ /E/ || flags ~ /W/) bad = 1
      } else {
        if (flags !~ /R/ || flags !~ /W/ || flags ~ /E/) bad = 1
      }
    }
    END { exit (loads == 3 && !bad) ? 0 : 1 }
  '; then
    die "Safe Runtime requires exactly three PT_LOAD segments: RX text and two RW data ranges"
  fi
fi

say "BUILD OK"
ls -lh "$OUT"
sha256sum "$OUT"
printf 'Payload output: %s\n' "$OUT"
if [ "$IS_SAFE_PAYLOAD" -eq 1 ]; then
  printf 'Safe Virtual DS4 payload log file: %s\n' "$LOG_PATH"
  printf 'Runtime: custom restricted Dlsym/relocation loader; SDK kernel/RTLD/patch CRT not linked.\n'
  printf 'Static dependencies: libkernel.sprx and libSceLibcInternal.sprx only.\n'
  printf 'Module loading: sceKernelLoadStartModule directly; Sysmodule dependency excluded.\n'
  printf 'Do not deploy until the LNC probe and target-specific Virtual DS4 checks pass.\n'
elif [ "$IS_SAFE_LNC_OBSERVER" -eq 1 ]; then
  printf 'Safe LNC Observer log file: %s\n' "$LOG_PATH"
  printf 'Runtime: custom restricted Dlsym/relocation loader; SDK kernel/RTLD/patch CRT not linked.\n'
  printf 'Probe behavior: UserService/LncUtil init plus guarded, read-only LNC queries; no VDA or KairoPad IPC.\n'
  printf 'Only this bounded LNC probe is intended for target ABI testing; the full payload is a separate build.\n'
elif [ "$IS_SAFE_OBSERVER_V7" -eq 1 ]; then
  printf 'Safe Observer v7 log file: %s\n' "$LOG_PATH"
  printf 'Runtime: custom restricted Dlsym/relocation loader; SDK kernel/RTLD/patch CRT not linked.\n'
  printf 'Probe behavior: transition-only Big-App/guarded GetAppStatus/guarded GetAppFocusedAppStatus observations; IsAppSuspended not resolved or called; no VDA or KairoPad IPC.\n'
elif [ "$IS_SAFE_OBSERVER_V6" -eq 1 ]; then
  printf 'Safe Observer v6 log file: %s\n' "$LOG_PATH"
  printf 'Runtime: custom restricted Dlsym/relocation loader; SDK kernel/RTLD/patch CRT not linked.\n'
  printf 'Probe behavior: guarded FW 14.00 GetAppFocusedAppStatus and IsAppSuspended calls; no VDA or KairoPad IPC.\n'
elif [ "$IS_SAFE_OBSERVER" -eq 1 ]; then
  printf 'Safe Observer log file: %s\n' "$LOG_PATH"
  printf 'Runtime: custom restricted Dlsym/relocation loader; SDK kernel/RTLD/patch CRT not linked.\n'
  printf 'Module loading: only sceKernelLoadStartModule from libkernel; no Sysmodule dependency in the Safe RTLD.\n'
  printf 'Probe behavior: same ObserverProbe v5 sampling; no VDA or IPC.\n'
elif [ "$IS_PROBE" -eq 1 ]; then
  printf 'Probe log file: %s\n' "$LOG_PATH"
  printf 'Probe behavior: read-only GetAppIdOfBigApp/GetAppStatus sampling and optional Dlsym-only checks; no VDA or IPC.\n'
else
  printf 'Manual stop file: /data/KairoPad.stop\n'
  printf 'Payload log file: %s\n' "$LOG_PATH"
  printf 'Do not deploy until the target-specific API checks have been reviewed.\n'
fi
