#!/usr/bin/env python3
"""Run clang-tidy across CtorWire test/example sources using Meson's compile_commands.json.

Usage:
    python3 scripts/run-clang-tidy.py <build-dir>
"""

from __future__ import annotations

import json
import os
import platform
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NoReturn


REPO_ROOT = Path(__file__).resolve().parent.parent
SOURCE_DIRS = ("tests", "examples")


def macos_sdk_extra_args() -> list[str]:
    if platform.system() != "Darwin":
        return []
    xcrun = shutil.which("xcrun")
    if xcrun is None:
        return []
    sdk = subprocess.run(
        [xcrun, "--show-sdk-path"],
        check=False,
        capture_output=True,
        text=True,
    )
    if sdk.returncode != 0:
        return []
    sdk_path = sdk.stdout.strip()
    if not sdk_path:
        return []
    return [
        f"--extra-arg-before=-isysroot{sdk_path}",
    ]


def fail(message: str) -> NoReturn:
    print(f"run-clang-tidy: {message}", file=sys.stderr)
    sys.exit(1)


def discover_sources(build_dir: Path) -> list[Path]:
    db_path = build_dir / "compile_commands.json"
    if not db_path.is_file():
        fail(f"missing {db_path}; run `meson setup {build_dir}` first")

    with db_path.open(encoding="utf-8") as handle:
        entries = json.load(handle)

    sources: list[Path] = []
    seen: set[Path] = set()
    for entry in entries:
        raw_file = entry.get("file")
        if not raw_file:
            continue
        path = Path(raw_file)
        if not path.is_absolute():
            path = (Path(entry.get("directory", build_dir)) / path).resolve()
        try:
            rel = path.relative_to(REPO_ROOT)
        except ValueError:
            continue
        if not rel.parts:
            continue
        if rel.parts[0] not in SOURCE_DIRS:
            continue
        if path in seen:
            continue
        seen.add(path)
        sources.append(path)

    sources.sort()
    return sources


def main() -> int:
    if len(sys.argv) != 2:
        fail("usage: run-clang-tidy.py <build-dir>")

    build_dir = Path(sys.argv[1]).resolve()
    if not build_dir.is_dir():
        fail(f"build directory not found: {build_dir}")

    clang_tidy = shutil.which("clang-tidy")
    if clang_tidy is None:
        fail("clang-tidy not found in PATH")

    sources = discover_sources(build_dir)
    if not sources:
        fail("no project sources discovered; enable tests or examples")

    extra_args = macos_sdk_extra_args()

    def check(source: Path) -> subprocess.CompletedProcess:
        cmd = [
            clang_tidy,
            "--quiet",
            "-warnings-as-errors=*",
            f"-p={build_dir}",
            *extra_args,
            str(source),
        ]
        return subprocess.run(
            cmd, cwd=REPO_ROOT, check=False, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True,
        )

    # Bound simultaneous compiler processes and keep diagnostics in source order.
    failed = False
    with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as workers:
        for source, result in zip(sources, workers.map(check, sources)):
            print(f"clang-tidy {source.relative_to(REPO_ROOT)}", flush=True)
            print(result.stdout, end="", flush=True)
            if result.returncode != 0:
                failed = True

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
