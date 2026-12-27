#!/bin/sh
# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Makes a copy of a test program whose debug information is removed,
# compressed or moved to another file
# (cmake/libstacktrail-unit-tests.cmake).
#
# Usage: process_test_binary.sh <kind> <program> <output>
#
# The environment names the tools (OBJCOPY, READELF, NM, XZ, DWZ) and the
# directory of the debug files found by build ID (BUILD_ID_DIR). A kind
# "dwz-<kind>" is <kind> on a program that dwz has processed; if dwz cannot do
# it, the output only ends with status 77, which CTest shows as skipped; with
# REQUIRE_ALL_TESTS=1 that is an error.

set -eu

if [ $# -ne 3 ]; then
  echo "usage: $0 <kind> <program> <output>" >&2
  exit 2
fi
kind=$1
input=$2
output=$3
tools=$(dirname "$0")
mkdir -p "$(dirname "$output")"
work=$output.tmp
rm -rf "$work"
mkdir "$work"
trap 'rm -rf "$work"' EXIT

# Moves the common part of the debug information of two copies to a file of
# its own, which the program refers to with .gnu_debugaltlink (-M): by a name
# in the same directory, or by an absolute one for a debug file that moves to
# another directory.
run_dwz() {
  case $kind in
    dwz-buildid*) common=$output.common.debug ;;
    *) common=$(basename "$output").common.debug ;;
  esac
  cp "$input" "$work/one"
  cp "$input" "$work/two"
  if "$DWZ" -m "$output.common.debug" -M "$common" \
    "$work/one" "$work/two"; then
    mv "$work/one" "$work/input"
  elif [ "${REQUIRE_ALL_TESTS:-0}" = 1 ]; then
    echo "dwz failed, and no test may be left out" >&2
    exit 1
  else
    echo "Skipping the test: dwz failed" >&2
    printf '#!/bin/sh\necho "skipped: dwz failed"\nexit 77\n' >"$work/output"
    chmod +x "$work/output"
    mv "$work/output" "$output"
    exit 0
  fi
  input=$work/input
}

install_debuginfo() {
  sh "$tools/install_debuginfo_for_buildid.sh" "$BUILD_ID_DIR" "$1"
}

# Writes $work/mini.xz: the function symbols that the dynamic symbol table
# lacks, as Fedora's "minidebuginfo" does.
make_minidebug() {
  # Without --defined-only, which the nm of OpenBSD does not have.
  "$NM" -D -P "$input" | awk '$2 !~ /^[Uvw]$/ { print $1 }' | sort >"$work/dynamic"
  "$NM" -P "$input" |
    awk '$2 == "T" || $2 == "t" || $2 == "D" || $2 == "d" { print $1 }' | sort >"$work/functions"
  comm -13 "$work/dynamic" "$work/functions" >"$work/keep"
  "$OBJCOPY" --only-keep-debug "$input" "$work/debug"
  "$OBJCOPY" -S --remove-section .gdb_index --remove-section .comment \
    --keep-symbols="$work/keep" "$work/debug" "$work/mini"
  "$XZ" "$work/mini"
}

case $kind in
  dwz | dwz-*)
    run_dwz
    kind=${kind#dwz}
    kind=${kind#-}
    ;;
esac

case $kind in
  "")
    cp "$input" "$work/output"
    ;;
  stripped)
    "$OBJCOPY" --strip-debug "$input" "$work/output"
    ;;
  gnudebuglink | gnudebuglinkfull)
    strip=--strip-debug
    if [ "$kind" = gnudebuglinkfull ]; then strip=--strip-all; fi
    "$OBJCOPY" --only-keep-debug "$input" "$output.debug"
    "$OBJCOPY" $strip --add-gnu-debuglink="$output.debug" "$input" "$work/output"
    ;;
  buildid | buildidfull)
    strip=--strip-debug
    if [ "$kind" = buildidfull ]; then strip=--strip-all; fi
    install_debuginfo "$input"
    "$OBJCOPY" $strip "$input" "$work/output"
    ;;
  minidebug)
    make_minidebug
    "$OBJCOPY" --strip-all --remove-section .comment \
      --add-section .gnu_debugdata="$work/mini.xz" "$input" "$work/output"
    ;;
  minidebug2)
    # The debug file found by build ID has the section as well. There is no
    # reason to do this, but it was causing an infinite recursion.
    make_minidebug
    "$OBJCOPY" --add-section .gnu_debugdata="$work/mini.xz" "$work/debug"
    install_debuginfo "$work/debug"
    "$OBJCOPY" --strip-all --remove-section .comment \
      --add-section .gnu_debugdata="$work/mini.xz" "$input" "$work/output"
    ;;
  *)
    echo "error: unknown kind '$kind'" >&2
    exit 2
    ;;
esac
mv "$work/output" "$output"
