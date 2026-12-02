# Changelog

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

### Notes
- PS4 SDK compilation and device tests are still pending on the target toolchain.
- Virtual DS4, transport, Klog owner watcher, and packaging remain deferred.
