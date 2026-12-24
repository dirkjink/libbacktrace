#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Writes the source archive of HEAD with the contents of all submodules:
#   source-archive.sh <prefix> <output.tar.gz>
# git archive alone, like GitHub's download archives, leaves each submodule
# an empty directory (docs/guide/submodules.md, "Source archives"). Here every
# submodule is archived with the same prefix plus its path and appended.
# Without submodules the bytes equal
#   git archive --format=tar --prefix=<prefix>/ HEAD | gzip -9n
# The timestamps come from the commits, so the archive is reproducible.

set -euo pipefail
if (($# != 2)); then
	echo "usage: $0 <prefix> <output.tar.gz>" >&2
	exit 2
fi
prefix=$1
output=$(realpath -m "$2")
cd "$(git rev-parse --show-toplevel)"

# Each submodule must be checked out at the commit the tree records:
# "-" is not initialized, "+" another commit, "U" a merge conflict.
if wrong=$(git submodule status --recursive | grep -v '^ '); then
	echo "error: submodules not at the recorded commit; run: git submodule update --init --recursive" >&2
	echo "$wrong" >&2
	exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git archive --format=tar --prefix="$prefix/" -o "$work/source.tar" HEAD
# $displaypath is relative to the top level, also for nested submodules.
# shellcheck disable=SC2016
git submodule --quiet foreach --recursive 'printf "%s\n" "$displaypath"' |
	while IFS= read -r path; do
		git -C "$path" archive --format=tar --prefix="$prefix/$path/" -o "$work/part.tar" HEAD
		tar --concatenate -f "$work/source.tar" "$work/part.tar"
	done
gzip -9n <"$work/source.tar" >"$output"
