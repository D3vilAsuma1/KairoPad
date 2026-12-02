# Compatibility test plan

Run every test with the same firmware, GoldHEN build, user account, keyboard, mouse, USB port/hub, and profile. Do not change several variables between tests.

## Test order

1. PS4 home screen: verify device detection and (where appropriate) virtual controller navigation.
2. Black Ops III: reproduce the previously working behavior.
3. Grand Theft Auto V: reproduce the failure with the identical key/button sequence.
4. Repeat each title after a cold launch and after returning from the system menu.

## Required observations

| Layer | Observation |
|---|---|
| Keyboard backend | Open status, connected state, key-down/up counts |
| Mouse backend | Open status, button counts, non-zero dx/dy counts |
| Mapper | Expected logical action and axis values |
| IPC | Packets sent/received, sequence gaps, validation errors |
| Virtual pad | Device ID, owner user ID, report return codes, reports/sec |
| Timeout | Last input timestamp, neutral state after disconnect |
| Game | Title ID/version, active player/user, whether any DS4 action registers |

## Minimal repeatable test sequence

- Press Space once; release.
- Hold W for two seconds; release.
- Hold D for two seconds; release.
- Move mouse horizontally and vertically.
- Click left mouse, then right mouse, then both.
- Press Escape once; release.

Record results separately for each title. Do not publish console account identifiers, IP addresses, or raw personal logs in public issues.
