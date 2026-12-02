# PS4 build notes

The PS4 target is intentionally not wired into the Makefile yet. Before adding it, record:

- OpenOrbis PS4 Toolchain path and commit/version;
- GoldHEN Plugin SDK commit/version;
- PS4 firmware and GoldHEN version used for testing;
- relevant SDK header paths and exact declarations for keyboard, mouse, virtual pad, and user assignment APIs;
- library/module load requirements and required PRX modules;
- exact build and link command lines.

Do not vendor proprietary SDK contents. Do not copy old project objects or binaries into this source tree. Backend source must compile from source using documented external toolchains.
