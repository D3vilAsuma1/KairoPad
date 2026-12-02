# Roadmap

- [x] New clean repository scaffold, separated from the older D3vilPS4 project.
- [x] Game-agnostic, host-testable mapping engine.
- [x] HID-usage-based keyboard snapshots (256-bit key set).
- [x] Data-driven Warzone-inspired QWERTZ preset.
- [x] Host tests for neutral output, movement, diagonal normalization, bindings, mouse aim, wheel events, inversion, clamping, custom profiles, and invalid-profile rejection.
- [ ] Verify and implement PS4 keyboard input diagnostics backend.
- [ ] Verify and implement PS4 mouse input diagnostics backend.
- [ ] Add a diagnostic-only PS4 build before virtual-pad injection.
- [ ] Implement versioned local IPC and neutral-on-timeout handling.
- [ ] Implement virtual DS4 backend from verified SDK declarations.
- [ ] Run broad system-menu and multi-genre game compatibility tests.
- [ ] Add runtime profile loading/editing and user configuration.
- [ ] Add optional release packaging only after runtime stability.

## Current migration step

- [x] Review D3vilPS4 tested input path and record provenance.
- [x] Add an input-only PS4 backend that normalizes IME keyboard and mouse reports into `KpInputSnapshot`.
- [ ] Compile `make ps4-input-check` with the local OpenOrbis / GoldHEN SDK.
- [ ] Run keyboard/mouse diagnostics on PS4 FW 14.00 / GoldHEN 2.4b18.14.
- [ ] Port KairoPad transport and Virtual DS4 backend after input tests pass.
