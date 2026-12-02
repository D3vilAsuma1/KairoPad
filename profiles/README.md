# Profiles

Profiles describe how normalized keyboard/mouse inputs map to logical DS4 controls. The mapping core does not know which game is running.

- `warzone_qwertz.json`: human-readable reference for the built-in Warzone-inspired QWERTZ preset.
- `src/profiles/warzone_qwertz.c`: compiled representation used by the current host tests.

The JSON profile is not parsed at runtime yet. Profile loading/editing is a later milestone. Optional game presets must remain data-only and must not introduce title detection into the mapper.
