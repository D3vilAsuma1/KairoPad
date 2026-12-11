# Profiles

Profiles describe how normalized keyboard/mouse inputs map to logical DS4 controls. The mapping core does not know which game is running.

- `default.json` is the schema-v3 universal default profile. The PS4 adapter loads it from `/data/KairoPad/profiles/default.json` when present; otherwise it falls back to the compiled profile.
- `warzone_qwertz.json` is the schema-v3 named reference for the built-in German QWERTZ preset.
- `../src/profiles/warzone_qwertz.c` is the compiled fallback used if the local JSON file is missing or invalid.
- `examples/` contains non-active game-profile and index-manifest examples. The current PS4 PRX does not automatically select those files by game identity.

The parser validates schema version, game metadata, HID usages, supported actions, binding count and profile invariants. Profiles are data only; they cannot contain scripts, executable code, syscalls or game-specific hooks.
