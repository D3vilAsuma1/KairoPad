# Game compatibility matrix

KairoPad is designed as a game-agnostic keyboard/mouse-to-virtual-DS4 bridge. The same input backend, transport, virtual device, and mapping core should be used for all titles. Profiles may supply different key-to-DS4 bindings as data; the core must never branch on game names, CUSA IDs, process names, or title versions.

Status values: `Unknown`, `Not tested`, `Works`, `Partial`, `Does not work`.

| Target / genre | KairoPad status | Prior prototype evidence | Notes |
|---|---|---|---|
| PS4 system UI | Not tested | Not recorded | Baseline for checking whether the virtual DS4 is visible to the active user. |
| Call of Duty: Black Ops III | Not tested | Works (user report) | Previous D3vilPS4 prototype only; must be reproduced with KairoPad. |
| Grand Theft Auto V | Not tested | Did not work as expected (user report) | Previous D3vilPS4 prototype only; cause unknown. |
| Other first-person / third-person shooters | Not tested | Not recorded | Broad target category; use controller defaults or a data-only profile. |
| Open-world / action-adventure games | Not tested | Not recorded | Test movement, camera, interaction, menus, and vehicle controls. |
| Racing / driving games | Not tested | Not recorded | Test analog trigger/axis behavior and steering response. |
| RPG / action RPG games | Not tested | Not recorded | Test menus, radial actions, camera, and long-session stability. |
| Sports / platform / fighting games | Not tested | Not recorded | Test buttons, D-pad, simultaneous inputs, and repeat behavior. |

Do not promote a title or genre to `Works` until the full test procedure, exact title/version, KairoPad build, and results are recorded. A success in one title is not proof of universal compatibility; a failure in one title is not a reason to hard-code that title into the mapper.
