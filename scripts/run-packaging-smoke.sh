#!/usr/bin/env sh
set -eu

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
work_dir="$(mktemp -d)"
trap 'rm -rf "$work_dir"' EXIT INT TERM

prefix="$work_dir/prefix"
meson setup "$work_dir/build" "$repo_root" \
  --prefix="$prefix" \
  -Dbuild_tests=false \
  -Dbuild_examples=false \
  >"$work_dir/meson-setup.log" 2>&1 || {
  cat "$work_dir/meson-setup.log" >&2
  exit 1
}
meson install -C "$work_dir/build" >"$work_dir/meson-install.log" 2>&1 || {
  cat "$work_dir/meson-install.log" >&2
  exit 1
}

pc_file="$(find "$prefix" -name ctorwire.pc -print -quit)"
if [ -z "$pc_file" ]; then
  echo "run-packaging-smoke: ctorwire.pc was not installed" >&2
  exit 1
fi
export PKG_CONFIG_PATH="$(dirname "$pc_file")${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
pkg-config --exists ctorwire

consumer="$work_dir/consumer"
mkdir -p "$consumer"
cat >"$consumer/main.cpp" <<'EOF'
#include <ctorwire/ctorwire.hpp>

struct Service {
  int value = 42;
};

int main() {
  auto injector = ctorwire::make_injector();
  return injector.create<Service>().value == 42 ? 0 : 1;
}
EOF

cat >"$consumer/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.20)
project(ctorwire_smoke LANGUAGES CXX)

find_package(ctorwire CONFIG REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE ctorwire::ctorwire)
EOF

cmake -S "$consumer" -B "$consumer/cmake-build" -DCMAKE_PREFIX_PATH="$prefix"
cmake --build "$consumer/cmake-build"
"$consumer/cmake-build/consumer"

# Verify the pkg-config cflags also compile and run a downstream translation unit.
cxx_cmd="${CXX:-c++}"
# Intentional word splitting on pkg-config output (compiler flags).
$cxx_cmd -std=c++23 $(pkg-config --cflags ctorwire) "$consumer/main.cpp" -o "$consumer/pc-consumer"
"$consumer/pc-consumer"

echo "run-packaging-smoke: OK"
