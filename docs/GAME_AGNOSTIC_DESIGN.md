# Game-agnostic compatibility design

KairoPad is a keyboard/mouse-to-virtual-DS4 bridge, not a BO3/GTA mapper.

## What universal means

The same input backend, transport, virtual DS4 device, and mapping algorithm are used regardless of the foreground game. The core emits ordinary logical DS4 buttons, sticks, and triggers. Games that accept the active DS4 controller should receive those controls according to their in-game controller settings.

Universal does not mean every game exposes identical actions or accepts every DS4 feature. A game can ignore controller input in a particular UI, require a particular user/device association, or use different default controller bindings. These differences are recorded as compatibility evidence. They do not justify adding hard-coded title detection to the core.

## Profile policy

- `default`: common controller mapping intended as a broad baseline.
- `warzone_qwertz`: keyboard/mouse binding preset inspired by common Warzone controls.
- optional game presets: data-only differences for a game's default control scheme, if evidence shows the preset is useful.

A profile can change keys, mouse buttons, wheel actions, aim sensitivity, Y inversion, and diagonal normalization. It cannot change the platform input backend or virtual-pad transport.

## Required validation sequence

1. Confirm the USB keyboard and mouse are detected by the PS4 backend.
2. Confirm raw events are read while the app/game is in focus.
3. Confirm raw events normalize to the expected HID usages and mouse deltas.
4. Confirm the selected profile produces the expected logical DS4 state.
5. Confirm the virtual DS4 is created and assigned to the logged-in user.
6. Confirm DS4 reports are accepted at the expected cadence and neutral timeout works.
7. Repeat the same test in multiple games and genres.

A game's `Works` status is assigned only after the full procedure passes on a recorded build and game version.
