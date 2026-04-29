build_dir := "build"

default:
    @just --list

format:
    #!/usr/bin/env sh
    set -eu
    files="$(find include tests examples -type f \( -name '*.hpp' -o -name '*.cpp' -o -name '*.ipp' -o -name '*.h' -o -name '*.cc' \))"
    if [ -z "$files" ]; then
      echo "no sources to format"
      exit 0
    fi
    # shellcheck disable=SC2086
    clang-format -i $files

format-check:
    scripts/check-format.sh

lint:
    @test -f "{{build_dir}}/compile_commands.json" || meson setup "{{build_dir}}"
    python3 scripts/run-clang-tidy.py "{{build_dir}}"
