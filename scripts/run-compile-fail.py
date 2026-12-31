#!/usr/bin/env python3
"""Run a compile-fail test for CtorWire.

Usage:
    run-compile-fail.py <compiler> [compiler_args... --] <source.cpp> <include_dir> [flags...]

The script compiles the source expecting:
1. The compiler to fail (non-zero exit code).
2. The combined stderr+stdout to contain the marker on the first
   ``// EXPECT-ERROR: <text>`` line of the source file.

Exits 0 on the expected failure, non-zero otherwise.
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

EXPECT_RE = re.compile(r"//\s*EXPECT-ERROR:\s*(.+?)\s*$")


def fail(message: str) -> int:
    print(f"run-compile-fail: {message}", file=sys.stderr)
    return 1


def read_expected(source: Path) -> str | None:
    try:
        for line in source.read_text(encoding="utf-8").splitlines():
            match = EXPECT_RE.search(line)
            if match:
                return match.group(1).strip()
    except OSError as exc:
        print(f"run-compile-fail: cannot read {source}: {exc}", file=sys.stderr)
    return None


def main() -> int:
    if len(sys.argv) < 4:
        return fail("usage: run-compile-fail.py <cxx> <source> <include_dir> [args...]")

    # Meson may supply a compiler launcher or required toolchain flags.
    if "--" in sys.argv:
        separator = sys.argv.index("--")
        compiler = sys.argv[1:separator]
        args = sys.argv[separator + 1:]
    else:
        compiler = [sys.argv[1]]
        args = sys.argv[2:]
    if not compiler or len(args) < 2:
        return fail("expected compiler, source and include directory")
    source = Path(args[0]).resolve()
    include_dir = Path(args[1]).resolve()
    extra = args[2:]

    if not source.is_file():
        return fail(f"source not found: {source}")
    if not include_dir.is_dir():
        return fail(f"include dir not found: {include_dir}")

    expected = read_expected(source)
    if expected is None:
        return fail(f"{source.name} is missing an `// EXPECT-ERROR: <text>` marker")

    cmd = [
        *compiler,
        "-std=c++23",
        "-fsyntax-only",
        f"-I{include_dir}",
        *extra,
        str(source),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)
    combined = result.stdout + result.stderr

    if result.returncode == 0:
        print(f"run-compile-fail: {source.name} compiled successfully but was expected to fail",
              file=sys.stderr)
        print(combined, file=sys.stderr)
        return 1
    if result.returncode < 0 or any(marker in combined for marker in (
        "recursive template instantiation exceeded", "template instantiation depth exceeds",
        "fatal error:", "internal compiler error",
    )):
        return fail(f"{source.name}: unexpected compiler failure:\n{combined[-1500:]}")
    if expected not in combined:
        print(
            f"run-compile-fail: {source.name} failed but did not contain expected diagnostic.",
            file=sys.stderr,
        )
        print(f"  expected: {expected}", file=sys.stderr)
        print("  actual output:", file=sys.stderr)
        print(combined, file=sys.stderr)
        return 1

    print(f"run-compile-fail: {source.name}: OK (matched: {expected!r})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
