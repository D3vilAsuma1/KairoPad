# Changelog

## 0.2.0-dev – game-agnostic mapping core

- Replaced the fixed Warzone-only mapper entry point with a validated, data-driven `KpProfile` API.
- Normalized keyboard snapshots to a 256-bit USB HID Usage Page 0x07 key set.
- Moved the Warzone-inspired QWERTZ bindings into a separate built-in profile.
- Added mouse wheel direction bindings and full digital L2/R2 actions.
- Added profile validation and custom-profile host tests.
- Clarified that game names and title IDs are compatibility test metadata, never core mapper branches.
- PS4 input and virtual-pad backends remain unimplemented pending SDK verification.
