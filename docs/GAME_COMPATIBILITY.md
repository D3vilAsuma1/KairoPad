# Game compatibility matrix

KairoPad is designed as a game-agnostic keyboard/mouse-to-virtual-DS4 bridge. The same input backend, transport, virtual device, and mapping core are used across titles. Profiles may supply different key-to-DS4 bindings as data; the core must never branch on game names, CUSA IDs, process names, or title versions.

Status values: `Unknown`, `Not tested`, `Works`, `Partial`, `Does not work`.

| Target / genre | KairoPad status | Evidence | Notes |
|---|---|---|---|
| Grand Theft Auto V (PS4) | **Works (user-reported)** | Four hours of stable gameplay reported on 2026-12-11 using the current build; PS4 Slim FW 14.00 / GoldHEN v2.4b18.14. | This is one target-specific test. It does not establish compatibility with every GTA mode, game update, or firmware. |
| PS4 system UI | Not tested | No complete compatibility test recorded. | Keep separate from in-game testing. |
| Call of Duty: Black Ops III | Not tested | Previous D3vilPS4 prototype only. | Must be reproduced with KairoPad. |
| Other first-person / third-person shooters | Not tested | Not recorded. | Use controller defaults or a data-only profile. |
| Open-world / action-adventure games | Not tested | Not recorded. | Test movement, camera, interaction, menus, and vehicles. |
| Racing / driving games | Not tested | Not recorded. | Test analog trigger/axis behaviour and steering response. |
| RPG / action RPG games | Not tested | Not recorded. | Test menus, radial actions, camera, and repeat behaviour. |
| Sports / platform / fighting games | Not tested | Not recorded. | Test buttons, D-Pad, simultaneous inputs, and repeat behaviour. |

Do not promote a title or genre to `Works` until the test record includes the exact title/build, KairoPad version, firmware, GoldHEN version, test duration, input actions and observed result. A success in one title is not proof of universal compatibility; a failure in one title is not a reason to hard-code that title into the mapper.
