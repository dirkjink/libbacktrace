#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause
# Builds and tests every platform directory of every package, not only the
# one that "auto" picks (docs/spec/platform.md, PLAT-2 and PLAT-3). The
# switches come from the build, never from a list here: the preset "ci"
# configures the workspace once, and every cache variable <PKG>_PLATFORM
# with a STRINGS property (CMakeCache.txt: <PKG>_PLATFORM-STRINGS) is one
# switch, its STRINGS the values.
#
# Per switch:
# - its values include "auto" (PLAT-2);
# - every other value: the preset "ci" (static, Release, warnings as errors)
#   with -D<PKG>_PLATFORM=<value>, the other switches left at "auto", then
#   build and every test, so that the unit test of each platform directory
#   runs (PLAT-3);
# - a value outside STRINGS stops the configuration with an error (PLAT-2).
#
# Linux is the only platform supported at present
# (docs/spec/toolset.md, TOOL-2), so
# every value must build and pass here; a directory that cannot is code no
# supported platform tests. A workspace without a switch passes.
#
# Needs VCPKG_ROOT, CMake, Ninja and jq. Build trees go to
# <build root>/<switch>-<value>.
#
# Usage: .github/scripts/check-platforms.sh [build root]

set -euo pipefail

if [ $# -gt 1 ]; then
  echo "usage: $0 [build root]" >&2
  exit 2
fi
trees=${1:-build/platforms}
: "${VCPKG_ROOT:?VCPKG_ROOT is not set (docs/guide/vcpkg.md)}"
invalid=not-a-platform

group() { if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::group::$*"; else echo "== $*"; fi; }
endgroup() { if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::endgroup::"; fi; }

group "discover the switches"
cmake --preset ci -B "$trees/discover"
endgroup

# Read into an array first, not by a loop on a pipe: every cmake, ctest and
# test program in the loop would inherit the list as its stdin
# (.github/scripts/standalone-build.sh).
# Only the switches of our packages: a submodule in external/ has its own CI.
layout=$(cmake -P .github/scripts/discover-layout.cmake)
prefixes=$(jq -r '[.packages[].name | ascii_upcase | gsub("[^A-Z0-9]"; "_")] | join("\\|")' <<<"$layout")
switch_list=$(sed -n "s/^\(\($prefixes\)_PLATFORM\)-STRINGS:INTERNAL=\(.*\)\$/\1\t\3/p" \
  "$trees/discover/CMakeCache.txt")
mapfile -t switches < <(printf '%s' "$switch_list" | sed '/^$/d')
if [ "${#switches[@]}" -eq 0 ]; then
  echo "platforms: no <PKG>_PLATFORM switch in the workspace, nothing to check"
  exit 0
fi

failures=0
for row in "${switches[@]}"; do
  IFS=$'\t' read -r switch value_list <<<"$row"
  IFS=';' read -r -a values <<<"$value_list"
  if [[ " ${values[*]} " != *" auto "* ]]; then
    echo "platforms: [PLAT-2] $switch offers ${value_list}, without auto" >&2
    failures=$((failures + 1))
  fi
  for value in "${values[@]}"; do
    if [ "$value" = auto ]; then
      continue
    fi
    tree=$trees/$switch-$value
    group "$switch=$value"
    if cmake --preset ci -B "$tree" "-D$switch=$value" \
        && cmake --build "$tree" \
        && ctest --test-dir "$tree" --output-on-failure --no-tests=error; then
      endgroup
      echo "platforms: $switch=$value builds and passes its tests"
    else
      endgroup
      echo "platforms: [PLAT-3] $switch=$value does not build or fails a test" >&2
      failures=$((failures + 1))
    fi
  done
  group "$switch=$invalid"
  if cmake --preset ci -B "$trees/$switch-$invalid" "-D$switch=$invalid"; then
    endgroup
    echo "platforms: [PLAT-2] $switch=$invalid configures, a value outside its STRINGS must stop with FATAL_ERROR" >&2
    failures=$((failures + 1))
  else
    endgroup
    echo "platforms: $switch=$invalid stops the configuration, as expected"
  fi
done

if [ "$failures" -gt 0 ]; then
  echo "platforms: $failures finding(s); the rules: docs/spec/platform.md" >&2
  exit 1
fi
echo "platforms: ok (${#switches[@]} switch(es))"
