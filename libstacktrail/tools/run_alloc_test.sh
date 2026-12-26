#!/bin/sh
# SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
#
# SPDX-License-Identifier: BSD-3-Clause

set -e

program=$1

if [ ! -f "$program" ]; then
    # Hard failure.
    exit 99
fi

allocs=$("$program" 2>&1)
# A program for Windows ends its lines with a carriage return, too.
allocs=$(printf '%s' "$allocs" | tr -d '\r')
case $allocs in
"" | 0 | *[!0-9]*)
    # Hard failure: without a number, the loop below would do nothing.
    echo "not a number of allocations: $allocs"
    exit 99
    ;;
esac

# This generates the following output:
# ...
# $ allocfail.sh
# allocs: 80495
# Status changed to 0 at 1
# Status changed to 1 at 3
# Status changed to 0 at 11
# Status changed to 1 at 12
# Status changed to 0 at 845
# ...
#
# We have status 0 for an allocation failure at:
# - 1 because stacktrail_create_state handles failure robustly
# - 2 because the fail switches stacktrail_full to !can_alloc mode.
# - 11 because failure of elf_open_debugfile_by_buildid does not generate an
#   error callback beyond the one for the allocation failure itself.

echo "allocs: $allocs"

# The sanitizers end a program with status 1 by default, which is also how the
# program says that an allocation failed. Give them a status of their own.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}exitcode=99"
UBSAN_OPTIONS="${UBSAN_OPTIONS:+$UBSAN_OPTIONS:}exitcode=99"
export ASAN_OPTIONS UBSAN_OPTIONS

step=1
i=1
passes=0
fails=0
prev_status=-1
while [ $i -le $allocs ]; do
    if "$program" $i >/dev/null 2>&1; status=$?; then
	true
    fi
    if [ $status -gt 1 ]; then
	echo "Unallowed fail found: $i"
	# Failure.
	exit 1
    fi

    # The test-case would run too long if we would exercise all allocs, unless
    # there are only a few, as on macOS, whose system libraries have no files.
    # A sample could miss those that matter there.
    # So, run with step 1 initially, and increase the step once we have 10
    # subsequent passes, and drop back to step 1 once we encounter another
    # failure.  This takes ~2.6 seconds on an i7-6600U CPU @ 2.60GHz.
    if [ $status -eq 0 ]; then
	passes=$(($passes + 1))
	if [ $passes -ge 10 ] && [ $allocs -gt 1000 ]; then
	    step=$((step * 10))
	    passes=0
	fi
    elif [ $status -eq 1 ]; then
	passes=0
	fails=$(($fails + 1))
	step=1
    fi

    if [ $status -ne $prev_status ]; then
	echo "Status changed to $status at $i"
    fi
    prev_status=$status

    i=$(($i + $step))
done

if [ $fails -eq 0 ]; then
    echo "No failing allocation had an effect"
    # Failure.
    exit 1
fi

# Success.
exit 0
