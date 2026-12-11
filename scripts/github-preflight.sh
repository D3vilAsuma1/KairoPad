#!/usr/bin/env bash
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel 2>/dev/null)" || {
  echo "ERROR: Run this script from inside a Git repository." >&2
  exit 2
}
cd "$ROOT"

failures=0
warnings=0

fail() { echo "[FAIL] $*"; failures=$((failures + 1)); }
warn() { echo "[WARN] $*"; warnings=$((warnings + 1)); }
pass() { echo "[ OK ] $*"; }

echo "KairoPad GitHub preflight"
echo "Repository: $ROOT"
echo

if [[ -f .gitignore ]]; then pass ".gitignore exists"; else fail ".gitignore is missing"; fi
if [[ -f Makefile ]]; then pass "Makefile exists"; else fail "Makefile is missing"; fi
if [[ -f README.md ]]; then pass "README.md exists"; else warn "README.md is missing (README_GITHUB_DRAFT.md is only a draft)"; fi
if [[ -f LICENSE ]]; then pass "LICENSE exists"; else warn "LICENSE missing: choose a license and confirm all source provenance before public release"; fi

# Files that should not normally be versioned in a source repository.
mapfile -t forbidden_files < <(git ls-files | grep -Ei '(^|/)[^/]+\.(prx|elf|oelf|sprx|pkg|o|a|dmp|core|log)$' || true)
if ((${#forbidden_files[@]})); then
  fail "Generated binaries / logs are tracked:"
  printf '  %s\n' "${forbidden_files[@]}"
else
  pass "No common generated binaries or log files are tracked"
fi

mapfile -t sdk_files < <(git ls-files | grep -Ei '(^|/)(PS4Toolchain|GoldHEN_Plugins_SDK|ps4-payload-sdk|\.tools)(/|$)|\.(sprx|self)$' || true)
if ((${#sdk_files[@]})); then
  fail "SDK / firmware / local toolchain material appears to be tracked:"
  printf '  %s\n' "${sdk_files[@]}"
else
  pass "No obvious SDK / firmware / local toolchain paths are tracked"
fi

mapfile -t env_files < <(git ls-files | grep -E '(^|/)\.env($|\.)' | grep -Ev '(^|/)\.env\.example$' || true)
if ((${#env_files[@]})); then
  fail "Environment / secret files are tracked:"
  printf '  %s\n' "${env_files[@]}"
else
  pass "No .env secret files are tracked"
fi

# Heuristic secret scan. Review every hit; this is not a complete secret scanner.
if git grep -nI -E '(github_pat_[A-Za-z0-9_]{20,}|gh[pousr]_[A-Za-z0-9]{20,}|AKIA[0-9A-Z]{16}|-----BEGIN (RSA |EC |OPENSSH )?PRIVATE KEY-----)' -- . ':!scripts/github-preflight.sh'; then
  fail "Potential credential / private-key pattern found. Review the matches above."
else
  pass "No common token / private-key patterns found by the heuristic scan"
fi

if git diff --check && git diff --cached --check; then
  pass "No whitespace errors in unstaged or staged diffs"
else
  fail "git diff --check reported whitespace errors"
fi

echo
echo "Tracked / working-tree status:"
git status --short

echo
echo "Summary: $failures failure(s), $warnings warning(s)."
if ((failures > 0)); then exit 1; fi
exit 0
