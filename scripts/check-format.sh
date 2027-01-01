#!/usr/bin/env sh
set -eu

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$repo_root"

list="$(mktemp)"
trap 'rm -f "$list"' EXIT

if command -v git >/dev/null 2>&1 &&
  { [ -e .git ] || git rev-parse --is-inside-work-tree >/dev/null 2>&1; }; then
  git ls-files -z --cached --others --exclude-standard -- \
    '*.hpp' '*.cpp' '*.ipp' '*.h' '*.cc' >"$list"
else
  find include tests examples -type f \
    \( -name '*.hpp' -o -name '*.cpp' -o -name '*.ipp' -o -name '*.h' -o -name '*.cc' \) \
    -print0 >"$list"
fi

if [ ! -s "$list" ]; then
  echo "check-format: no C++ source files found" >&2
  exit 1
fi

# NUL-delimited names, and "--" so a filename cannot be read as a flag.
xargs -0 clang-format --dry-run --Werror -- <"$list"
