# Contributing

Thanks for helping improve KairoPad.

## Development rules

1. Keep the mapping core independent of PS4 SDK headers.
2. Add host tests for every mapping or state-transition change.
3. Do not guess PS4 NIDs, exports, structure sizes, or function signatures. Link a matching SDK header, upstream source, or reproducible symbol inspection in the pull request.
4. Keep keyboard/mouse acquisition, mapping, transport, and virtual-pad output as separate modules.
5. Log device lifecycle and error codes; never log passwords, account tokens, or private user data.
6. Preserve a safe neutral output on disconnect, timeout, or backend failure.
7. Document the PS4 firmware, GoldHEN version, game title/version, and test procedure for compatibility claims.

## Pull requests

- Explain the problem and expected behavior.
- Include host-test output (`make test`).
- For PS4 behavior, include exact hardware/software versions and a concise log excerpt with personal details removed.
