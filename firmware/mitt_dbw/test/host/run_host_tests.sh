#!/usr/bin/env bash
# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
#
# Host unit tests of the decision code (06 §7). g++ only, no Teensy needed:
#   cd firmware/mitt_dbw && ./test/host/run_host_tests.sh
#
#   1. Layer rules (06 §1, §7), checked on #include lines. Any hit fails before anything is built:
#      an include that is never called is a layer violation that compiling and linking miss.
#   2. Every include/core and include/config header compiles on its own.
#   3. Every src/core/**/*.cpp is compiled once; every test/host/test_*.cpp is linked with all of
#      them and run. Output goes to .host_build/ (git-ignored), rebuilt from scratch every run.
# Include paths are -Iinclude -Itest/host only (no -Isrc, no Arduino.h), so decision code that
# uses Arduino fails here. Exit code 0 only when every rule holds and every test passes.
set -euo pipefail
cd "$(dirname "$0")/../.."

CXX=${CXX:-g++}
CXXFLAGS=(-std=c++17 -O1 -Wall -Wextra -Werror -Iinclude -Itest/host)
OUT=.host_build

# ---- 1. Layer rules ---------------------------------------------------------------------------
echo "== layer rules"

# Only #include lines count, and only the name between <> or "", so a file name written in a
# comment is never a hit (06 §7).
INCLUDE_LINE='^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]'

# Prints file:line:<name> (or "name") for every #include in the given paths that exist.
includes() {
  local p paths=()
  for p in "$@"; do
    if [[ -e $p ]]; then paths+=("$p"); fi
  done
  if ((${#paths[@]} == 0)); then return 0; fi
  grep -rHnE --include='*.h' --include='*.cpp' "$INCLUDE_LINE" "${paths[@]}" |
    sed -E 's/^([^:]+:[0-9]+:)[^<"]*([<"][^>"]*[>"]).*$/\1\2/' || true
}

failures=0

# report <rule> <hits>: prints the hits of a broken rule and counts it.
report() {
  if [[ -n $2 ]]; then
    echo "LAYER RULE BROKEN: $1" >&2
    sed 's/^/  /' <<<"$2" >&2
    failures=$((failures + 1))
  fi
}

# forbid <rule> <ERE> <paths...>: no #include in the paths may name a match of the ERE.
forbid() {
  local rule=$1 re=$2
  shift 2
  report "$rule" "$(includes "$@" | RE=$re awk -F: '$3 ~ ENVIRON["RE"]')"
}

report "headers live in include/ only, none in src/ (06 §1)" "$(find src -name '*.h' | sort)"

# Only .h under include/{config,core} and .cpp under src/core: the grep below and the host
# build see no other file, so another kind (.c, .cc, .hpp) would skip both (06 §1, §7).
report "config and core: .h in include/, .cpp in src/ only (06 §1, §7)" \
  "$(find include/config include/core -type f ! -name '*.h'; find src/core -type f ! -name '*.cpp')"

NO_LIBS='Arduino|Wire|QuadEncoder|Watchdog_t4|EEPROM'     # Teensy libraries
NO_LIBS+='|micro_ros|rcl|rclc|rmw|mitt_msgs|sensor_msgs'  # micro-ROS and messages
CORE_NO="$NO_LIBS|hal/|uros/|app/|config/vehicle_config"  # + upper layers, vehicle constants
forbid "core: no Arduino, micro-ROS, hal/, uros/, app/ or vehicle constants (06 §7)" \
  "$CORE_NO" include/core src/core
forbid "hal: no uros/ or app/ (06 §7)" 'uros/|app/' include/hal src/hal
forbid "uros: no hal/ or app/ (06 §7)" 'hal/|app/' include/uros src/uros
forbid "config: no other layer, no Arduino or micro-ROS (06 §1 rule 3, §7)" \
  "$NO_LIBS|core/|hal/|uros/|app/" include/config
# Our headers are named from include/ (06 §1), so no path can step around the rules above.
forbid "include paths start at include/: no ./ or ../ (06 §1)" '^[<"]\.\.?/|/\.\./' \
  include src test/host

report "config/vehicle_config.h only from src/app/ and src/uros_echo.cpp (06 §7)" \
  "$(includes include src test/host |
    awk -F: '$3 ~ /vehicle_config/ && $1 !~ /^src\/app\// && $1 != "src/uros_echo.cpp"')"

if ((failures > 0)); then
  echo "layer rules: $failures broken" >&2
  exit 1
fi
echo "layer rules: ok"

# ---- 2. Headers on their own ------------------------------------------------------------------
echo "== headers"
rm -rf "$OUT"
mkdir -p "$OUT/obj"

# vehicle_config.h needs -D MITT_VEHICLE: never in a host test, only syntax-checked below with
# -D MITT_VEHICLE=2.
headers=0
while IFS= read -r header; do
  if ! printf '#include "%s"\n' "${header#include/}" |
    "$CXX" "${CXXFLAGS[@]}" -fsyntax-only -x c++ -; then
    echo "does not compile on its own: $header" >&2
    exit 1
  fi
  headers=$((headers + 1))
done < <(find include/config include/core -name '*.h' ! -name vehicle_config.h | sort)
# vehicle_config.h too (from stage 2 on), for one vehicle: no #warning (-Wno-cpp), so -Werror
# still holds.
if [[ -e include/config/vehicle_config.h ]]; then
  if ! printf '#include "config/vehicle_config.h"\n' |
    "$CXX" "${CXXFLAGS[@]}" -DMITT_VEHICLE=2 -Wno-cpp -fsyntax-only -x c++ -; then
    echo "does not compile on its own: include/config/vehicle_config.h" >&2
    exit 1
  fi
  headers=$((headers + 1))
fi
echo "headers: $headers ok"

# ---- 3. Build and run -------------------------------------------------------------------------
echo "== build"
objs=()
while IFS= read -r src; do
  obj="$OUT/obj/${src#src/}"
  obj=${obj%.cpp}.o
  mkdir -p "$(dirname "$obj")"
  "$CXX" "${CXXFLAGS[@]}" -c "$src" -o "$obj"
  objs+=("$obj")
done < <(find src/core -name '*.cpp' | sort)
echo "src/core: ${#objs[@]} files"

tests=()
while IFS= read -r t; do
  tests+=("$t")
done < <(find test/host -maxdepth 1 -name 'test_*.cpp' | sort)
if ((${#tests[@]} == 0)); then
  echo "no test/host/test_*.cpp found" >&2
  exit 1
fi

echo "== run"
failed=()
for t in "${tests[@]}"; do
  bin="$OUT/$(basename "$t" .cpp)"
  "$CXX" "${CXXFLAGS[@]}" "$t" ${objs[@]+"${objs[@]}"} -o "$bin"
  if ! "$bin"; then failed+=("$(basename "$bin")"); fi
done

if ((${#failed[@]} > 0)); then
  echo "host tests FAILED: ${failed[*]}" >&2
  exit 1
fi
echo "host tests: all ${#tests[@]} files passed"
