# Roadmap

## Completed / currently implemented

- [x] Game-agnostic C11 mapping core with validated profile input.
- [x] 256-bit USB HID keyboard snapshots and normalized mouse snapshots.
- [x] Native PS4 keyboard backend using `libSceKeyboard` and mouse backend using `libSceMouse`.
- [x] Built-in German QWERTZ profile with WASD movement, mouse-to-right-stick aim, mouse buttons and four arrow-key D-Pad bindings.
- [x] Preserve the currently tested mouse sensitivity (`1048576u`) in the built-in profile and default JSON profile.
- [x] Schema-v3 JSON decoding and local universal `default.json` profile loading, with compiled C-profile fallback.
- [x] Host tests for mapper, arrow-key D-Pad mapping, profile validation, JSON parsing, profile file adapter, IPC, lifecycle, game detection, update version parsing and Safe RTLD bounds.
- [x] KPAD-v1 loopback UDP sender/receiver implementation and host-tested packet codec.
- [x] Separate manually started Virtual DS4 system payload and SystemService app-focus observer.
- [x] User-reported four-hour stable GTA V (PS4) test on PS4 Slim FW 14.00 / GoldHEN v2.4b18.14 (2026-12-11).

## Remaining work

- [ ] Expand compatibility testing across PS4 system UI, additional games, firmware versions and long sessions.
- [ ] Record separate tests for HOME/Quick Menu focus, suspend/resume, true game close, payload restart and keyboard/mouse hotplug during gameplay.
- [ ] Integrate validated game identity with the PRX so it can select optional game-specific profile files automatically.
- [ ] Add profile editing/configuration UI and an installer/package only after the runtime and configuration path are stable.
- [ ] Finalize public contribution/release process and community support channels.
- [ ] Review third-party license implications before publishing any built payload binary; source and external SDK dependencies must remain clearly separated.

## Development rule

Do not add title-specific branches to `src/core/mapper.c`. New compatibility behaviour must be expressed as validated data or a separately reviewed platform adapter with host tests where possible.
