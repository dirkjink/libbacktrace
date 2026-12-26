#!/bin/sh
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Builds the program of foreign_program.test.c for another system or
# processor: once with each combination of DWARF version and optimization, with
# the other ways to write debug information that the target has, as a release
# without debug information, and as a release that strip has made smaller.
#
# Usage: build_foreign_program.sh <target> <source directory> <output directory>
#
# <target> is a target of Clang, or gcc:<target> for a GCC of that name. Needs
# CLANG, LLD (the directory of ld.lld and ld64.lld), NM, STRIP and, for macOS,
# DSYMUTIL in the environment, or GCC and its NM and STRIP: llvm-nm leaves the
# first static function out of a Windows program of GCC.
#
# Writes <output directory>/<variant>, <variant>.symbols with the symbols that
# nm finds, and the list "programs". Each line of it has what a backtrace can
# show of the program, and its path:
#   lines    functions, files and lines: built with -g
#   names    only the names of functions: a release without -g
#   nothing  neither: the release after strip; its .symbols are from before

set -eu

target=$1
source=$2
output=$3
# The root of the package, for #include <libstacktrail/...>.
include=$source/../../..

rm -rf "$output"
mkdir -p "$output"

# The program has no library: nothing may call one, and the entry point is its
# own. Without the tables for unwinding, which would need one on some targets.
# Without unrolled loops: Clang 18 gives an instruction there that it has merged
# the function of one line and the number of another.
common="-fno-unroll-loops -ffreestanding -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables"

# build <variant> <option>...: with debug information
build() {
	variant=$1
	shift
	compile "$variant" -g "$@"
	case $target in
	*-apple-*) "$DSYMUTIL" "$program" ;;
	esac
	printf 'lines %s\n' "$program" >>"$output/programs"
}

# compile <variant> <option>...: sets $program
compile() {
	program=$output/$1$suffix
	shift
	case $target in
	gcc:*)
		"$GCC" $common "-I$include" "$@" -nostdlib $static "-Wl,-e,$entry" \
			-o "$program" "$source/main.c" "$source/second.c"
		;;
	*-apple-*)
		for file in main second; do
			"$CLANG" "--target=$target" $common "-I$include" "$@" -c -o "$program.$file.o" "$source/$file.c"
		done
		# The linker wants a system library that has this one symbol.
		cat >"$output/libSystem.tbd" <<-EOF
			--- !tapi-tbd
			tbd-version: 4
			targets: [ $arch-macos ]
			install-name: /usr/lib/libSystem.B.dylib
			current-version: 1
			exports:
			  - targets: [ $arch-macos ]
			    symbols: [ dyld_stub_binder ]
			...
		EOF
		"$LLD/ld64.lld" -arch "$arch" -platform_version macos 11.0 11.0 -e "$entry" \
			-o "$program" "$program.main.o" "$program.second.o" "$output/libSystem.tbd"
		;;
	*)
		"$CLANG" "--target=$target" $common "-I$include" "$@" -nostdlib $static "--ld-path=$LLD/ld.lld" \
			"-Wl,-e,$entry" -o "$program" "$source/main.c" "$source/second.c"
		;;
	esac
	"$NM" --numeric-sort --defined-only "$program" >"$program.symbols"
}

arch=${target%%-*}
entry=start
suffix=
static=
case $target in
i686-w64-* | gcc:i686-w64-* | *-apple-*) entry=_start ;;
*-w64-*) ;;
*) static=-static ;;
esac
case $target in
*-w64-*) suffix=.exe ;; # The linkers add it if it is missing.
esac

# Clang before 19 writes addresses instead of offsets to .debug_line_str into
# the line tables of DWARF 5 for Windows, which no reader can use.
versions="4 5"
newest=5
case $target in
gcc:*) ;;
*-w64-*)
	if [ "$("$CLANG" -dumpversion | cut -d. -f1)" -lt 19 ]; then
		echo "Clang before 19: no DWARF 5 for $target"
		versions=4
		newest=4
	fi
	;;
esac

for dwarf in $versions; do
	for level in 0 2; do
		build "dwarf$dwarf-O$level" "-gdwarf-$dwarf" "-O$level"
	done
done

compile release -O2 -DNDEBUG
printf 'names %s\n' "$program" >>"$output/programs"

release=$program
program=$output/stripped$suffix
"$STRIP" -o "$program" "$release"
cp "$release.symbols" "$program.symbols"
printf 'nothing %s\n' "$program" >>"$output/programs"

# Every function in a section of its own, and without the one that is not used:
# the units have lists of ranges, and debug information for code that is gone.
case $target in
*-apple-*) ;;
*) build sections "-gdwarf-$newest" -O2 -ffunction-sections -Wl,--gc-sections ;;
esac

case $target in
gcc:*) ;;
*-linux-*)
	build pie -gdwarf-5 -O2 -fPIE -static-pie
	build zlib -gdwarf-5 -O2 -gz=zlib
	build zstd -gdwarf-5 -O2 -gz=zstd
	case $target in
	x86_64-* | aarch64-*) build dwarf64 -gdwarf-5 -gdwarf64 -O2 ;;
	esac
	;;
esac
