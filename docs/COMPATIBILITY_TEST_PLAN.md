# Compatibility test plan

## Goal

Measure whether KairoPad's common input-to-virtual-DS4 pipeline is accepted by a broad range of PS4 software. The test plan is not limited to BO3 or GTA V, and neither title receives special treatment in the mapping core.

## Controlled setup

Record the KairoPad commit/build, PS4 firmware, GoldHEN version, active user, USB keyboard and mouse models, selected profile, title ID/version, and in-game controller settings. Use the same input sequence across titles wherever the game exposes equivalent actions.

## Layer-by-layer checks

1. USB keyboard and mouse enumerate and open.
2. Key events normalize to expected USB HID Usage Page 0x07 IDs; mouse buttons/deltas/wheel are correct.
3. The selected profile is validated and the mapper emits the expected logical DS4 buttons, axes, and triggers.
4. IPC packets pass validation, sequence handling, and receiver counters.
5. The virtual DS4 exists and is assigned to the currently logged-in user.
6. DS4 reports are accepted at the expected cadence; disconnect and timeout return to neutral.
7. The game responds to controller input with the game’s normal controller settings.

## Genre coverage

Test, as titles are available, at least one title from each category:

- first-person / third-person shooter;
- open-world / action-adventure;
- racing / driving;
- RPG / action RPG;
- sports / platform / fighting;
- system UI (separate baseline).

## Result rules

- `Works`: all required layers pass and core gameplay/menu actions respond consistently.
- `Partial`: controller is detected but one or more actions or modes fail.
- `Does not work`: repeatable failure after lower layers have been shown to pass.
- `Not tested` / `Unknown`: insufficient evidence.

Never attribute a failure to a game until the lower layers are instrumented. Record game-specific observations as test metadata; do not add title-specific branches to `src/core`.
