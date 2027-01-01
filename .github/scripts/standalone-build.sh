#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Builds every package on its own, as a consumer would, and then runs its
# functional tests against the installation (docs/spec/layout.md, LAY-2;
# docs/spec/testing.md, TEST-3).
# The packages come from the layout discovery (discover-layout.cmake), in
# build order, so there is no list to keep in sync.
#
# Per package: configure with the vcpkg toolchain and VCPKG_MANIFEST_DIR
# set to its enclosing workspace (the root or workspaces/<name>,
# rule DEP-1), build, test, install; then configure, build and
# test its tests/ against the installation: a library through
# CMAKE_PREFIX_PATH, a program through CMAKE_PROGRAM_PATH.
#
# Each workspace installs into a prefix of its own below
# <prefix root>/<static|shared>, so the two kinds never mix. A
# package of a nested workspace sees only its workspace's prefix, a root
# package also those of the nested workspaces. So a nested package that
# finds a package outside its workspace fails here, as it would after its
# workspace has moved into a repository of its own (rule LAY-13).
#
# The libraries are static by default; "shared" builds them as shared
# libraries (BUILD_SHARED_LIBS), so that the functional tests run against a
# shared installation too: exports, RPATH and the installed package
# configuration (rule TEST-3). Every ctest run fails when it finds no test,
# so a test that drops out of the build cannot pass unnoticed.
#
# libunwindtrail, which libstacktrail links, is installed first, from the
# submodule in external/ (rule DEP-21).
#
# Every package must install its license, the same text as the LICENSE of
# the repository, to share/licenses/<package>/ (rule LIC-4).
#
# Needs VCPKG_ROOT, CMake, Ninja, git and jq. Build trees go to
# build/standalone/<static|shared>/<package path>.
#
# Usage: .github/scripts/standalone-build.sh <prefix root> [static|shared]

set -euo pipefail

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
  echo "usage: $0 <prefix root> [static|shared]" >&2
  exit 2
fi
prefix_root=$1
libraries=${2:-static}
case "$libraries" in
  static) shared=OFF ;;
  shared) shared=ON ;;
  *) echo "usage: $0 <prefix root> [static|shared]" >&2; exit 2 ;;
esac
trees=build/standalone/$libraries
root=$PWD
toolchain=${VCPKG_ROOT:?VCPKG_ROOT is not set (docs/guide/vcpkg.md)}/scripts/buildsystems/vcpkg.cmake
layout=$(cmake -P "$root/.github/scripts/discover-layout.cmake")

group() { if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::group::$*"; else echo "== $*"; fi; }
endgroup() { if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::endgroup::"; fi; }

# The prefix of a workspace: root, or the nested workspace's name.
prefix_of() {
  if [ "$1" = . ]; then echo "$prefix_root/$libraries/root"; else echo "$prefix_root/$libraries/${1#workspaces/}"; fi
}

# The lists are read into arrays first, not by a loop on a pipe or a
# process substitution: there the loop's stdin is the list, and every
# cmake, ctest and test program in the loop inherits it, so a test that
# reads stdin would swallow the remaining packages and the script would
# still exit with 0. A failing jq stops the script here (set -e), which it
# would not inside a process substitution.
nested_list=$(jq -r '.nested[].path' <<<"$layout")
package_list=$(jq -r '.packages[] | [.path, .workspace, .kind, (.tests | tostring)] | @tsv' <<<"$layout")
mapfile -t nested < <(printf '%s' "$nested_list" | sed '/^$/d')
mapfile -t packages < <(printf '%s' "$package_list" | sed '/^$/d')
if [ "${#packages[@]}" -eq 0 ]; then
  echo "error: the layout discovery found no package" >&2
  exit 1
fi

nested_prefixes=""
for ws in "${nested[@]}"; do
  nested_prefixes="$nested_prefixes;$(prefix_of "$ws")"
done

# The submodule that libstacktrail links is installed separately, as a user does
# it (rule DEP-21).
unwindtrail=external/unwindtrail/libunwindtrail
group "$unwindtrail: build and install ($libraries)"
cmake -S "$unwindtrail" -B "$trees/$unwindtrail" -G Ninja \
  -DLIBUNWINDTRAIL_BUILD_TESTS=OFF "-DBUILD_SHARED_LIBS=$shared" </dev/null
cmake --build "$trees/$unwindtrail" </dev/null
cmake --install "$trees/$unwindtrail" --prefix "$(prefix_of .)" </dev/null
endgroup

built=0
for row in "${packages[@]}"; do
  IFS=$'\t' read -r path ws kind tests <<<"$row"
  prefix=$(prefix_of "$ws")
  search=$prefix
  if [ "$ws" = . ]; then search="$prefix$nested_prefixes"; fi
  manifest=$root
  if [ "$ws" != . ]; then manifest=$root/$ws; fi
  vcpkg_args=(--toolchain "$toolchain" "-DVCPKG_MANIFEST_DIR=$manifest")

  group "$path: build, test and install ($kind, $libraries, manifest of workspace $ws)"
  # stdin from /dev/null: no configure step, build or test reads input.
  options=()
  if [ "$path" = libstacktrail ]; then options=(-DLIBSTACKTRAIL_UNWINDER=unwindtrail); fi
  cmake -S "$path" -B "$trees/$path" -G Ninja "${vcpkg_args[@]}" "${options[@]}" \
    "-DCMAKE_PREFIX_PATH=$search" "-DBUILD_SHARED_LIBS=$shared" </dev/null
  cmake --build "$trees/$path" </dev/null
  ctest --test-dir "$trees/$path" --output-on-failure --no-tests=error </dev/null
  cmake --install "$trees/$path" --prefix "$prefix" </dev/null
  if ! cmp "$root/LICENSE" "$prefix/share/licenses/${path##*/}/LICENSE"; then
    echo "error: $path does not install the repository's LICENSE (rule LIC-4)" >&2
    exit 1
  fi
  endgroup

  if [ "$tests" = true ]; then
    group "$path/tests: against the installation"
    if [ "$kind" = library ]; then
      cmake -S "$path/tests" -B "$trees/$path-tests" -G Ninja "${vcpkg_args[@]}" \
        "-DCMAKE_PREFIX_PATH=$search" </dev/null
    else
      cmake -S "$path/tests" -B "$trees/$path-tests" -G Ninja \
        "-DCMAKE_PROGRAM_PATH=$prefix/bin" </dev/null
    fi
    cmake --build "$trees/$path-tests" </dev/null
    ctest --test-dir "$trees/$path-tests" --output-on-failure --no-tests=error </dev/null
    endgroup
  fi
  built=$((built + 1))
done
echo "built, tested and installed ${built} of ${#packages[@]} package(s) ($libraries)"
