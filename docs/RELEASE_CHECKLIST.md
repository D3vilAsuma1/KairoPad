# GitHub Publication and Release Checklist

This checklist is intentionally conservative. A successful local gameplay test does not by itself establish that the repository is safe and legally ready for public distribution.

## 1. Source and history

- [ ] Review `git status --short` and inspect every modified, staged, and untracked file.
- [ ] Confirm the latest working-tree changes are represented in the source you intend to publish.
- [ ] Review commit history for accidental logs, binaries, secrets, SDKs, firmware modules, or personal paths. Removing a file in a later commit does not remove it from Git history.
- [ ] Confirm the built-in profile and `profiles/default.json` agree on the intended bindings, if both are shipped.
- [ ] Confirm the current known-good mouse gain remains `1048576u` unless deliberately changed and retested.

## 2. Tests and hardware evidence

- [ ] Run `make test` and retain the output locally.
- [ ] Run `make ps4-input-check`.
- [ ] Build the GoldHEN PRX and separate system payload from source.
- [ ] Verify a clean startup, keyboard input, mouse aim / buttons, D-pad arrows, disconnect/reconnect, Quick Menu, app exit, and a neutral state on sender timeout.
- [ ] Keep the four-hour GTA V test as maintainer-reported evidence, not a universal compatibility claim.
- [ ] Redact logs before sharing. Remove user/account IDs, device identifiers, IP/MAC addresses, local paths, and unrelated system log lines.

## 3. Secrets and excluded material

- [ ] Run `scripts/github-preflight.sh` from the repository root.
- [ ] Ensure `.gitignore` is present and review ignored files with `git status --ignored --short`.
- [ ] Ensure no `.env`, private key, token, password, personal Klog, PS4 firmware module, proprietary SDK, or local toolchain directory is tracked.
- [ ] Ensure no generated `.prx`, `.elf`, `.oelf`, `.pkg`, object file, or other build output is tracked unless a specific release policy intentionally permits it.
- [ ] Review all vendored and adapted code for origin, license compatibility, attribution, and required notices.

## 4. Licensing

- [ ] Confirm who owns the copyright in every source file.
- [ ] Identify and review code adapted from earlier D3vilPS4 work and every third-party component.
- [ ] Confirm the MIT license covers only KairoPad-authored material and review every adapted or vendored source boundary.
- [ ] Verify `THIRD_PARTY.md`, the vendored MIT `LICENSE` / `NOTICE`, and external SDK licence conditions.
- [ ] Do not bundle a built payload binary until its exact external build inputs and redistribution terms have been reviewed.

## 5. Documentation and GitHub settings

- [x] Update `README.md` and the main documentation to match the current native-keyboard, JSON-default-profile and four-hour GTA V test state. Recheck every command and feature claim before publishing.
- [x] Add `CONTRIBUTING.md`, `SECURITY.md`, and issue / pull-request templates.
- [ ] Add a changelog and version policy before making tagged releases.
- [ ] Configure repository description, topics, default branch, issue templates, and private vulnerability reporting.
- [ ] Decide whether GitHub Discussions will be enabled.
- [ ] Create the Discord server later, configure moderation and rules, then add its invite to the README.

## 6. First public push

Only after the checks above are complete:

```sh
git status --short
git diff --check
git diff --cached --check
git add README.md .gitignore CONTRIBUTING.md SECURITY.md docs .github scripts
git status --short
git diff --cached --stat
git commit -m "Prepare KairoPad for public development"
```

Review the staged diff before committing. Then add the remaining reviewed source files and push to the intended GitHub repository. Do not use `git add .` until the ignored/untracked files have been reviewed.
