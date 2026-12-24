#!/bin/sh
# SPDX-FileCopyrightText: 2019-2026 Free Software Foundation, Inc.
#
# SPDX-License-Identifier: BSD-3-Clause

# Extract build-id from src, and copy debug info of src to
# $build_id_dir/aa/bb...zz.debug.

set -e

objcopy=${OBJCOPY:-objcopy}
readelf=${READELF:-readelf}

build_id_dir="$1"
src="$2"

buildid=$(LC_ALL=C "$readelf" -n "$src" \
	      | grep "Build ID" \
	      | awk '{print $3}')

prefix=$(echo $buildid \
	     | sed 's/^\(.\{2\}\).*/\1/')

remainder=$(echo $buildid \
		| sed 's/^.\{2\}//')

dir=$build_id_dir/$prefix
dst=$dir/$remainder.debug

mkdir -p "$dir"

"$objcopy" --only-keep-debug "$src" "$dst.$$"
mv -f "$dst.$$" "$dst"
