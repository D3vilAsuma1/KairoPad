> **Status: proposal only (historical design document, 2026-12-08).** Since this document was drafted, schema-v3 JSON decoding and local loading of the universal `default.json` profile have been implemented. The current PS4 PRX still does not select profiles automatically by game identity; remote HTTPS retrieval, manifest signature verification, profile indexing, and updater integration remain future work.

# KairoPad – Community Profiles, Game Detection & Update Design

**Status:** architecture proposal + host-tested C core skeleton. This is not yet a drop-in patch for the active KairoPad repository. The PS4 filesystem, UDP control channel, JSON parser, HTTPS transport and Ed25519 verifier are explicit integration tasks.

## 1. What the current KairoPad already has

- The mapping engine is data-driven: `kp_mapper_map(snapshot, profile, output)` accepts a `KpProfile`; the core does not need game-specific branches.
- `KP_PROFILE_WARZONE_QWERTZ` is still compiled into the PRX and is currently selected directly by `input_diag.c`.
- `profiles/warzone_qwertz.json` has existed as a readable reference, but runtime JSON parsing/loading has not yet been integrated.
- The standalone system payload already observes the active PS4 Big App through the existing SystemService lifecycle observer. A Big App ID is available; a Title ID is optional and should only be used when the current FW-specific observer can resolve it reliably.
- The PRX sends input state to the payload over the existing KPAD UDP channel on port 3233. Keep that packet format stable.

The current gain requires `KpProfile.mouse_sensitivity_q8` to be 32-bit (`uint32_t`); the active sensitivity/stability patch changed it accordingly. Do not copy this scaffold into an older tree where the field is still `uint16_t`.

## 2. Recommended runtime architecture

```text
PS4 SystemService observer (existing payload)
              |
              v
        GameDetector
   Big App ID + optional Title ID
              |
              | new small control datagram: KPGM v1, localhost:3234
              v
    GoldHEN PRX (existing input bridge)
              |
        ProfileLoader
   local -> verified cache -> remote -> default -> compiled fallback
              |
              v
       existing kp_mapper_map()
              |
              | existing KPAD v1 input stream, localhost:3233
              v
      Virtual DS4 system payload
```

**Why the control channel?** The payload already has the game identity; the PRX is the component that owns the mapper and must select the `KpProfile`. A compact reverse control channel avoids duplicating the fragile SystemService observer in the PRX. The new `KPGM` message only communicates identity (`app_id`, optional `title_id`, state, sequence and CRC); it does not replace or alter KPAD v1.

The PRX should listen on `127.0.0.1:3234` using a non-blocking socket. The payload sends a `KPGM` identity message when the tracked Big App changes and repeats it at a low rate so a lost datagram does not leave the wrong profile active. The PRX validates magic/version/length/CRC, loads only when identity changes, then switches the profile between input-poll iterations. If the payload/control channel is absent, keep the current universal default profile.

### PS4 identity source

Do not use a window title on PS4; there is no general PC-like foreground-window-title interface for this feature. Use:

1. SystemService Big App ID (the existing target-tested source).
2. Title ID such as `CUSA02624` only when an independently verified title-ID lookup is available on the target firmware.
3. Never guess from a process name or executable path.

If only Big App ID is available, `profiles/examples/index.json` maps it to the correct profile filename. This supports multiple app IDs/firmware variants pointing to one Title-ID profile.

## 3. Folder / file layout

```text
KairoPad/
├── VERSION
├── version.example.json
├── include/kairopad/
│   ├── game_detector.h
│   ├── profile_loader.h
│   ├── update_checker.h
│   └── version.h                 # generated from VERSION during build
├── src/
│   ├── core/
│   │   ├── game_detector.c
│   │   ├── profile_loader.c
│   │   └── update_checker.c
│   └── platform/ps4/
│       ├── payload/game_detector_ps4.c   # adapts existing app observer
│       ├── profile_storage_ps4.c          # bounded file IO + JSON parser
│       ├── community_https_ps4.c          # TODO: verified HTTPS transport
│       └── profile_control_ipc.c          # KPGM listener/sender, port 3234
├── profiles/
│   ├── README.md
│   ├── default.json
│   ├── index.json
│   ├── index.json.sig
│   ├── CUSA02624.json
│   └── ...one JSON per community profile...
├── config/
│   └── settings.json             # opt-in telemetry, update channel, etc.
├── cache/                        # generated/runtime cache; never committed
│   └── profiles/
├── tools/
│   ├── validate_profiles.py
│   ├── sign_profiles.py
│   └── make_release_manifest.py
├── tests/
│   ├── test_game_detector.c
│   ├── test_profile_loader.c
│   └── test_update_checker.c
└── docs/
    ├── COMMUNITY_PROFILES.md
    ├── UPDATE_SECURITY.md
    └── TELEMETRY_PRIVACY.md
```

The repository's `profiles/` directory is the source/development copy. The installer should deploy runtime data to `/data/KairoPad/profiles/` and cache to `/data/KairoPad/cache/profiles/`. Do not assume the PS4 can read the PC project's working directory.

## 4. Profile format

Schema version 3 adds game identity metadata while retaining the existing mapper fields. `default.json` is the universal fallback and carries the current known-good QWERTZ mapping. A game profile contains only data consumed by `KpProfile`; it cannot contain scripts, executable code, syscalls, or game-specific hooks.

Example files included:

- `profiles/default.json` – Warzone-inspired QWERTZ universal fallback.
- `profiles/examples/CUSA02624.json` – example title-specific profile using the observed test identity. Its game name is intentionally marked as an example; verify the exact title/build before publishing it to the community.
- `profiles/examples/index.json` – maps Title IDs and/or Big App IDs to file names and SHA-256 hashes.

Loading order:

1. Local game-specific profile (`CUSAxxxx.json` or index-mapped filename).
2. Verified cached community profile.
3. One remote lookup for this game identity; verify manifest signature + profile SHA-256 + schema, then cache atomically.
4. Local `default.json`.
5. Compiled `KP_PROFILE_WARZONE_QWERTZ` as final emergency fallback if the default file is missing/corrupt.

A missing or invalid file is a normal load failure, not a fatal error. Validate `schema_version`, all fields, HID usages, action values, binding count (`KP_PROFILE_MAX_BINDINGS`), and `kp_profile_validate()` before activation. Bound JSON size (suggested 16 KiB/profile), reject path traversal (`..`, `/`, `\\` in filenames), and do not allocate from untrusted length fields.

The `KpProfileLoader` in this scaffold receives platform callbacks. `load_and_decode()` is where a bounded parser such as a vendored, pinned `jsmn` tokenizer should translate JSON into `KpLoadedProfile`. A parser is intentionally not fabricated here because the current KairoPad tree has no JSON dependency and adding one requires license review, bounds tests and schema tests.

## 5. GameDetector module

`src/core/game_detector.c` is platform-neutral. It consumes validated values from the existing payload observer, validates the optional Title ID character set, and reports `CHANGED`, `UNCHANGED`, or `NO_GAME`.

**TODO – PS4 adapter:** implement `game_detector_ps4.c` around the existing `kp_payload_app_observer_find_big_app()` / SystemService implementation. Preserve the existing focus/suspend/close logic; do not make profile selection responsible for the virtual-device lifecycle. Send KPGM v1 to the PRX only after a stable, validated identity is available.

## 6. ProfileLoader module

`src/core/profile_loader.c` owns the priority and fallback policy, validates every decoded `KpProfile`, and logs which source was chosen. The adapter callbacks have distinct responsibilities:

- `resolve_game_filename()` reads the local, signed/installed profile index and maps Title ID / App ID to a safe basename.
- `load_and_decode()` performs bounded filesystem read + JSON decoding + metadata match.
- `fetch_verified_remote()` first checks the cache; only if absent/stale does it contact the HTTPS endpoint. It must verify the signed manifest and file hash before atomically caching the JSON.

The loaded structure owns its `profile_id` and `display_name` strings. Keep the final `KpLoadedProfile` in stable storage (e.g. PRX-global active-profile storage); do not copy it by value after loading because `KpProfile.id` and `.display_name` point into the owned arrays.

**TODO – PRX integration:** add the KPGM control listener to the existing PRX worker, call `kp_profile_loader_load()` on game identity changes, and pass `&g_active_profile.profile` to the existing `kp_mapper_map()`. Do not parse JSON in the 100 Hz input hot loop.

## 7. UpdateChecker / GitHub policy

`src/core/update_checker.c` contains a host-testable SemVer parser/comparator and asks a platform callback for already-validated release metadata. The platform callback is responsible for HTTPS, certificate validation, GitHub host/repository allowlisting, response size/time limits, JSON decoding and signature validation.

For Beta releases, do **not** rely on GitHub's `/releases/latest` endpoint: GitHub documents that it returns the latest published non-prerelease, non-draft release. Query `/repos/{owner}/{repo}/releases` and select the intended channel, or retrieve a known tag. The public release endpoints can be used without auth for public repositories. See [GitHub REST API – Releases](https://docs.github.com/en/rest/releases/releases).

GitHub's release asset API now exposes SHA-256 `digest` values for release assets; that is useful for integrity checks, but a checksum alone does not authenticate a manifest that could itself be replaced. Sign the profile/release manifest with Ed25519; embed only the public verification key in KairoPad, and keep the private key in a protected release workflow. See [GitHub release asset digests](https://github.blog/changelog/2025-06-03-releases-now-expose-digests-for-release-assets/) and [GitHub release integrity verification](https://docs.github.com/en/code-security/how-tos/secure-your-supply-chain/secure-your-dependencies/verify-release-integrity).

**Important safety/reliability design:**

- Automatic checking is fine; automatic replacement of a currently loaded PRX/ELF and automatic reboot/restart are not.
- `UpdateChecker` only reports an update. A future installer/updater should download to a staging path, verify signature + SHA-256 + compatibility, ensure the PRX/payload are stopped, back up configuration, ask the user, and only then replace files. Require a manual restart.
- Community profile JSON is data and can be hot-loaded after validation. Executable components require a separate signed release/package flow.
- Never embed a GitHub PAT/token in the public PRX or payload. Use public anonymous reads or a separate backend if authentication ever becomes necessary.
- The current project has a local UDP IPC transport, not an internet HTTPS transport. Do not claim online updates work until a PS4 TLS adapter is implemented and target-tested.

## 8. Profile manifest and signatures

`profiles/examples/index.json` is a lookup manifest. Sign its exact canonical bytes with Ed25519 and publish `index.json.sig`. Each entry's SHA-256 protects the corresponding profile bytes against corruption or substitution relative to the signed manifest. The trust chain is:

`embedded public key -> Ed25519(index.json) -> SHA-256(profile JSON) -> schema validation -> kp_profile_validate()`.

The SHA-256 placeholder in the example index must be replaced by a generated 64-character lowercase hex digest; it is deliberately not a valid production hash. Profile-signing tooling must sign the exact bytes that are shipped (no post-sign whitespace/line-ending rewrite). Do not implement custom cryptography. Choose a small audited Ed25519 implementation whose licence and PS4 build compatibility have been reviewed, or keep remote profiles disabled until the verifier is ready.

## 9. Opt-in unknown-game telemetry

Default setting: `telemetry.enabled = false`.

When disabled, unknown game identities remain local and may be shown in a small diagnostic log only. When enabled explicitly by the user, KairoPad may queue/send only:

- Title ID and/or Big App ID,
- KairoPad SemVer,
- optional PS4 firmware version,
- optional coarse profile schema version.

Never collect keystrokes, mouse movement, controller buttons, account/user IDs, console serial/MAC, usernames, local paths, IP addresses, or raw logs. Show the data fields and destination before enabling; allow disable/delete queue; rate-limit to one report per unknown game ID. No telemetry should be uploaded from the input hot loop.

## 10. Versioning recommendation

Use **`1.3.0-beta.1`** as the first SemVer string if the existing `1.03` label means major 1 / minor 3. `1.03` itself is not a valid SemVer release string and does not declare a patch or prerelease channel.

Suggested progression:

- `1.3.0-beta.1`, `.2`, `.3` – feature-complete beta iterations / fixes.
- `1.3.0-rc.1` – release candidate.
- `1.3.0` – first stable 1.3 line.
- `1.3.1` – backwards-compatible bug fix after stable.
- `1.4.0` – backward-compatible new feature/profile-schema additions.
- `2.0.0` – breaking IPC or profile-schema change.

Keep the GoldHEN plugin descriptor's numeric `g_pluginVersion` separate from SemVer. The current PRX metadata `0x00000103` should not be replaced with a string. Generate a shared `version.h` for plugin/payload logs and place the same SemVer in `version.json`, README, changelog, release tag and package manifest. Keep `profile_schema` and `KPAD protocol version` separate from product version.

## 11. Integration sequence

1. Add these three core files + host tests to the active tree; add them to the host Makefile and PS4 link object lists.
2. Add strict JSON decoding and schema tests; keep default compiled profile as emergency fallback.
3. Add KPGM v1 control channel on port 3234; leave KPAD v1 port 3233 untouched.
4. Add local profile index resolution and atomic cache.
5. Add Ed25519 verification + HTTPS adapter; only then enable community download.
6. Add UpdateChecker as a low-priority, check-only worker; no automatic binary overwrite.
7. Add opt-in telemetry last, after privacy documentation and an explicit consent setting exist.

## 12. Host tests

Run in this scaffold:

```sh
make clean
make test
```

The three tests cover identity-change detection, local/default/built-in profile loading policy and SemVer comparison. They do **not** certify the PS4 adapters, JSON parser, HTTPS transport, signature implementation or end-to-end KPGM integration.
