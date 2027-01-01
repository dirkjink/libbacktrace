# Testing guide

How to test stacktrail: run the tests, understand what they cover, test the readers
of other systems on Linux, and add a test. For changes to the library itself; to
use it in a program, see the [usage guide](usage.md).

The commands start in the root of the repository. Unless a section says otherwise,
they were run on x86-64 Ubuntu 24.04.

## Run the tests {#run}

Without any setup beyond CMake, Ninja and a C compiler:

```sh
cmake -S libstacktrail -B build/libstacktrail -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/libstacktrail
ctest --test-dir build/libstacktrail --output-on-failure -j8
```

With the presets, which add the compiler warnings and need
[vcpkg](https://dirkjink.github.io/cmake-canonical/guide/vcpkg/):

```sh
export VCPKG_ROOT=~/vcpkg
cmake --workflow --preset ci
```

| Preset | What it finds | Command |
| --- | --- | --- |
| `ci` | failures in an optimized build; warnings are errors | `cmake --workflow --preset ci` |
| `asan` | wrong memory access and undefined behavior | `cmake --preset asan && cmake --build --preset asan && ctest --preset asan` |
| `multi` | differences between Debug and Release | `cmake --workflow --preset multi` |
| `shared` | mistakes that only a shared library shows | as `asan`, with `shared` |
| `tidy` | findings of clang-tidy; runs no tests | `cmake --preset tidy && cmake --build --preset tidy` |
| `docs` | measures the [coverage](#coverage) | `cmake --workflow --preset docs` |
| `fuzz` | crashes with arbitrary input, see [fuzzing](#fuzzing) | needs Clang |

Before a pull request, run at least `ci` and `asan`.

### Run a single test {#single}

```sh
ctest --preset ci -N                                    # list the tests
ctest --preset ci -R '^libstacktrail\.sort\.test$'       # one test
ctest --preset ci -R elf                                # all with "elf" in the name
ctest --preset ci -R foreign_program -V                 # with the whole output
ctest --preset ci --rerun-failed --output-on-failure    # those that failed last
```

Without presets, `--test-dir build/libstacktrail` replaces `--preset ci`.

A test is an ordinary program, so a debugger can start it. Those with arguments show
them with `ctest -N -V`:

```sh
gdb --args build/ci/libstacktrail/libstacktrail.elf.elf.test.64
```

### Names of the tests {#names}

A test is named after its source, with dots instead of slashes. What follows `.test`
is a variant.

| Name | Meaning |
| --- | --- |
| `libstacktrail.elf.elf.test.64` | `libstacktrail/elf/elf.test.c`, for 64-bit files |
| `libstacktrail.stacktrail.test.dwarf5` | `libstacktrail/stacktrail.test.c`, compiled with DWARF 5 |
| `….alloc`, `…-alloc` | with `malloc()` and `read()` instead of `mmap()`; in the tests of the readers, allocations also fail on request |
| `….fuzz` | the replay of the inputs of a [fuzz target](#fuzzing) |
| `libstacktrail-tests.basics` | a functional test in `libstacktrail/tests/` |

## Run all tests {#all}

Tests that need a missing tool are left out. The configuration names what is missing:

```
-- libstacktrail: tests are left out, missing: dwz, clang, ld64_lld, …
```

So a green run does not mean that everything was tested. This makes a missing tool
an error:

```sh
cmake --preset ci -DLIBSTACKTRAIL_REQUIRE_ALL_TESTS=ON
```

All of them on Ubuntu 24.04, with the libraries that the tests of the decompressors
compare with:

```sh
sudo apt-get install binutils xz-utils dwz liblzma-dev libzstd-dev zlib1g-dev \
  clang-20 lld-20 llvm-20 gcc-mingw-w64-x86-64
```

What each tool is for: [toolset](TOOLSET.md#test-tools). One group of tests needs a
repository instead of a tool, see [files of other tools](#object-testfiles).

## What the tests cover {#kinds}

A backtrace takes three steps: walk the stack, read the program's file, and find
the function and line for each address. The file is the difficult part, because
its form depends on the system, the processor, the compiler and its options.
Several kinds of tests share the work:

| Kind | Input | Shows | Runs on |
| --- | --- | --- | --- |
| [Own program](#own-program) | the test program itself | the whole path, from the call to the line | the system of the build |
| [Crafted files](#crafted) | small files that the test writes | each branch of a reader, also for damaged files | every system |
| [Programs for other systems](#foreign-programs) | one program, built by several compilers | that the readers understand today's compilers | 64-bit Linux |
| [Files of other tools](#object-testfiles) | files that other people built | that they understand tools that are not at hand | 64-bit little-endian |
| [Parts of the library](#parts) | data in memory | sorting, allocation, decompression, DWARF | every system |
| [Fuzzing](#fuzzing) | arbitrary bytes | that no input leads to a crash, an endless loop or memory that is left | Linux and other ELF systems, for all formats |
| [Functional tests](#functional) | an installed library | that a user can link and call it | the system of the build |

One build of the library reads one file format. The tests build it several more
times, once for each format, as `libstacktrail_format_<format>`. That is how the
readers of macOS and Windows run on Linux.

What a single test checks, and why, stands at the top of its `main()`. The page
[test evidence](tests/test-evidence.md) lists this text for each test of the latest
run on `master`.

### The test program itself {#own-program}

`stacktrail.test.c`, `fileline.test.c`, `symtab.test.c`, `threads.test.c` and others call
the library and compare the result with their own source. The same source is built
with DWARF 5, 64-bit DWARF, link time optimization and compressed debug information.

`tools/process_test_binary.sh` changes copies of the finished program: it moves the
debug information to another file (`gnudebuglink`, `buildid`, `dwz`), keeps only a small
symbol table (`minidebug`), or removes everything (`stripped`).

The test `libstacktrail.module.test.relative` starts the program by a relative
name and changes directory before the first lookup. It checks that a second
state can open the module by the returned path. The ELF tests use a hard link
to reproduce the behavior of NetBSD's `curproc/file` without mounting procfs.
They also check that another file at the loader's path cannot supply debug
information and that an empty module list leaves no open PIE descriptor.

### Crafted files {#crafted}

`elf/elf.test.c`, `macho/macho.test.c` and `pecoff/pecoff.test.c` write
small files byte by byte and look addresses up in them. The helpers are in
`libstacktrail/libstacktrail/testing/`: `object_file.h` for files and lookups,
`dwarf_unit.h` for debug information.

This is the place for a special case that no compiler produces on demand, such as a
wrong length or a second architecture. The variants `alloc` go further:

- **Damage:** the file is cut off or changed at each byte. The result may be wrong,
  but the lookup must end, and what it reports must be readable.
- **No memory:** each allocation fails in turn. The failure must be reported, and
  names may be missing but not wrong.

Such files show what the author of the test knows about a format. The next two kinds
show what the tools really write.

### Programs for other systems {#foreign-programs}

`foreign_program.test.c` needs no other system: Clang and LLD build
[one small program](https://github.com/dirkjink/stacktrail/blob/master/libstacktrail/libstacktrail/testing/foreign_program/main.c)
for Linux, macOS and Windows on several processors, GCC and MinGW build it too, and
the test reads the results without running them. The program has no libraries and
combines several cases: functions inlined into each other, two functions with
the same name, code that the compiler moves, `#line`, and long names.

Each target gets the program in three states, which a user meets too:

| Build | Must be found |
| --- | --- |
| with debug information (`-g`) | function, file and line, through all inlined functions |
| release (`-O2`, without `-g`) | the name of the function only |
| release after `strip` | nothing, and above all no wrong name |

```sh
ctest --preset ci -R foreign_program
```

Without LLD and MinGW, only the program of the GCC at hand is tested. On other systems,
use a container. It prints the results of all twelve targets:

```sh
docker run --rm -v "$PWD/libstacktrail:/src:ro" ubuntu:24.04 sh -e -c '
  apt-get update -qq
  apt-get install -yqq --no-install-recommends gcc libc6-dev cmake ninja-build binutils \
    clang-20 lld-20 llvm-20 gcc-mingw-w64-x86-64 >/dev/null
  cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug
  cmake --build /build
  ctest --test-dir /build -R foreign_program -V'
```

**Expected results** are in `libstacktrail/tests/data/foreign-program/`, one file for
each target:

```
[dwarf5-O2]
0x0000000000201253  inner inlined.h:15 < middle inlined.h:22 < nested main.c:40
```

The test ignores the addresses there, because each version of a compiler gives
others, and compares the current ones with `nm`. The
[README](https://github.com/dirkjink/stacktrail/blob/master/libstacktrail/tests/data/foreign-program/README.md)
beside the files explains their structure and how to update them.

**To add a case** to the program: write the function in `main.c`, mark its lines with
`// BEGIN`, `// END` and `// AT`, call it from `start()`, and add the chain to the
table `chains` in the test. The lines of all functions below move, so all expected
files need an update.

### Files of other tools {#object-testfiles}

`object_testfiles.test.c` reads files from
[object-testfiles](https://github.com/gimli-rs/object-testfiles): programs built by Go,
mold, Apple's and Microsoft's tools, and for processors such as MIPS and LoongArch.
The repository has no license, so its files are not copied here, and the tests are left
out without a clone:

```sh
git clone https://github.com/gimli-rs/object-testfiles.git <dir>
git -C <dir> checkout 45bbe3a8a29928fb220942dcf4b56e48622bac6a
LIBSTACKTRAIL_OBJECT_TESTFILES_DIR=<dir> cmake --workflow --preset ci
```

The expected results are in `libstacktrail/tests/data/object-testfiles/`, with a
[README](https://github.com/dirkjink/stacktrail/blob/master/libstacktrail/tests/data/object-testfiles/README.md)
about their format. Here the addresses are compared too, since the files never
change.

### Parts of the library {#parts}

`sort.test.c`, `mmap.test.c`, `publish.test.c`, `view.test.c`, `read.test.c`, `dwarf_forms.test.c`, `dwarf_nesting.test.c` and
`elf/elf_{zlib,zstd,lzma}.test.c` call internal functions. They find the cause of a
failure faster than a wrong backtrace does. The tests
`libstacktrail.private.platform_config.*` check that certain mistakes do not compile.

### Functional tests {#functional}

`libstacktrail/tests/` uses the public headers only. It is built with the package, or on its
own against an installed library:

```sh
cmake --install build/libstacktrail --prefix "$PWD/build/prefix"
cmake -S libstacktrail/tests -B build/tests -DCMAKE_PREFIX_PATH="$PWD/build/prefix"
cmake --build build/tests
ctest --test-dir build/tests
```

### The C++ library {#cpp}

`libstacktrail-cpp` reads no files itself, so its tests are few: unit tests of
`stacktrace.hpp` and of the demangler, and functional tests in
`libstacktrail-cpp/tests/`. The test `basics` is compiled as C++17, C++20 and C++23,
because the header has more in newer standards, and `no_exceptions` with
`-fno-exceptions`. On Apple silicon, `no_exceptions` also shows that CMake passes
`-funwind-tables` on to the program; without it, the trace is empty. The test `standard`
compares the library with `std::stacktrace`, if the compiler has it;
`-DLIBSTACKTRAIL_CPP_REQUIRE_STD_STACKTRACE=ON` makes that an error otherwise. The tests
compare the result of `is_supported()` with the expectation set at build time.
The workspace defaults to `LIBSTACKTRAIL_CPP_TESTS_SUPPORTED=OFF` when the C
linker finds no unwinder or `LIBSTACKTRAIL_PLATFORM` selects the reader for another
system. To build without an unwinder on purpose, set
`-DLIBSTACKTRAIL_HAVE_UNWIND=OFF`; to test the unwinder of the compiler
instead of unwindtrail, set `-DLIBSTACKTRAIL_UNWINDER=compiler`. Without any, the tests of the C library that need a backtrace fail
then. When testing a separate installation without an unwinder, set
`-DLIBSTACKTRAIL_CPP_TESTS_SUPPORTED=OFF` explicitly.
They run with the whole workspace:

```sh
cmake -S . -B build/workspace -G Ninja
cmake --build build/workspace
ctest --test-dir build/workspace -R '^libstacktrail-cpp'
```

## Test another platform {#platforms}

Reading files of all formats is tested on Linux. What is left needs the real system:
walking the stack, finding the modules that are loaded into the running program, and the
system's compiler.

| Platform | How |
| --- | --- |
| macOS | [as above](#run), on a Mac with the Xcode command line tools; `dsymutil` is among them |
| Windows | as above, in the shell UCRT64 or CLANGARM64 of [MSYS2](https://www.msys2.org/) |
| musl | in a container, see below |
| 32-bit x86 | `CFLAGS="-m32 -O2"` before the first `cmake`, with the package `gcc-multilib` |

```sh
docker run --rm -v "$PWD/libstacktrail:/src:ro" alpine:3.23 sh -e -c '
  apk add --no-cache build-base cmake samurai xz xz-dev zlib-dev zstd-dev
  cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug
  cmake --build /build
  ctest --test-dir /build --output-on-failure'
```

Files with the other byte order are not supported: a little-endian machine cannot read a
program for a big-endian one.

### Threads {#threads}

ThreadSanitizer needs a build of its own. It fails to start with some
randomized addresses, hence `setarch`:

```sh
CFLAGS="-O1 -g -fsanitize=thread" cmake -S libstacktrail -B build/tsan -G Ninja
cmake --build build/tsan --target libstacktrail.threads.test
setarch --addr-no-randomize ctest --test-dir build/tsan -R '^libstacktrail\.threads\.test$'
```

## Add a test {#add}

### Choose the kind {#choose}

| Change | Test |
| --- | --- |
| a branch of a reader, a damaged file | a case in the `*.test.c` of that reader, with a [crafted file](#crafted) |
| a form of debug information | `dwarf_forms.test.c`; `dwarf_nesting.test.c` for depth |
| something that a compiler writes | [the program for other systems](#foreign-programs) |
| behavior of the running program | `stacktrail.test.c`, or a test of its own |
| a crash with some input | the input in the [corpus](#fuzzing), and a case that names the cause |

Often a case in an existing test is enough. A bug fix needs a test that fails
without the fix.

### Write it {#write}

A new test is a file `<name>.test.c` beside the code. `main()` starts with three
statements, which the page of test evidence shows:

```c
// SPDX-FileCopyrightText: 2026 <your name>
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdlib.h>

int main(void) {
  // What is tested: a lookup in a file that does not exist.
  // Success criteria: one error that names the file, and no frame.
  // Why it matters: a wrong path is a common mistake; without the name in
  //   the message, it is hard to find.
  struct lookup result;

  object_file_set_flags(STACKTRAIL_FLAG_FILE_ONLY);
  result = path_pcinfo("./no-such-file", 0x1000);
  check_error("missing file", &result, "no-such-file");
  check_that("no frame", result.calls == 0);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
```

`check_that()`, `check_symbol()`, `check_frame()` and `check_error()` print `PASS` or `FAIL`
with the given text and count the failures.
[`STACKTRAIL_FLAG_FILE_ONLY`](usage.md#look-into-another-file) makes the library read the given file instead of
the running program, so the test behaves the same on every system.

Then one line in `libstacktrail/cmake/libstacktrail-unit-tests.cmake`, in the section that
says where the test can run:

```cmake
libstacktrail_add_unit_test(libstacktrail/missing_file.test.c SOURCES ${libstacktrail_object_file_sources})
```

`VARIANT`, `LIBRARY`, `OPTIONS` and `DEFINITIONS` build one source several times. They
are described in `libstacktrail-test-functions.cmake`.

### Check that it can fail {#mutation}

A test that passes proves little until it has failed once. Break the code that it
covers, for example change `<` to `<=` or leave out a check, and run it:

```sh
ctest --preset ci -R '^libstacktrail\.missing_file\.test$'            # passes
# change the library, then:
cmake --build --preset ci && ctest --preset ci -R missing_file       # must fail
git diff                                                             # undo the change
```

If it still passes, the data are often too uniform: two functions that begin at the same
line, or a wrong value that happens to be the right one.

### Rules {#rules}

- No network, no waiting for a certain time, no order between tests: CTest runs them in
  parallel. Files that a test writes have a name of their own
  (`object_file_path()`).
- Expected values come from the source, the format's specification or another tool, not
  from the output of the library.
- The test compiles without warnings with GCC and Clang, also for 32 bits and Windows.
- These checks pass:

```sh
python3 .github/scripts/generate-test-catalog.py --check    # the three statements
clang-format-20 --dry-run --Werror <files>
codespell <files>
```

## Fuzzing {#fuzzing}

A fuzz target (`*.fuzz.c`) gives arbitrary bytes to the DWARF reader, to a
decompressor, or as a whole file to the reader of ELF, Mach-O or PE/COFF. The first
8 bytes of such a file are the address to look up. In a normal run, it only replays the files in
`libstacktrail/fuzz/corpus/<target>/`. The search for new inputs needs Clang and, on Ubuntu,
the package `libclang-rt-20-dev`:

```sh
CC=clang-20 CXX=clang++-20 cmake --preset fuzz
cmake --build --preset fuzz --target libstacktrail.dwarf.fuzz
mkdir -p build/fuzz-corpus
build/fuzz/libstacktrail/libstacktrail.dwarf.fuzz -max_total_time=60 \
  build/fuzz-corpus libstacktrail/fuzz/corpus/libstacktrail.dwarf.fuzz
```

New inputs go to the first directory. A finding is written to a file
`crash-…`, `timeout-…` or `oom-…` in the current directory. Start the program with this file
as its only argument to repeat it. Copy the file to the corpus, fix the code, and the
normal test run keeps checking it.

## Coverage {#coverage}

The [report](https://dirkjink.github.io/stacktrail/coverage/) of `master` is
published. For a local one, install
[gcovr](https://gcovr.com/) and Doxygen, which the preset `docs` needs too:

```sh
cmake --workflow --preset docs
gcovr --root . --filter 'libstacktrail/libstacktrail/' \
  --exclude '.*\.test\.c$' --exclude '.*\.fuzz\.c$' --exclude '.*/testing/.*' \
  --html-details build/docs/coverage.html build/docs
```

A covered line was executed, not checked. Use the report to find code without a
test, and [a deliberate mistake](#mutation) to judge a test.

## What CI runs {#ci}

Every pull request runs these jobs of
[build.yml](https://github.com/dirkjink/stacktrail/blob/master/.github/workflows/build.yml),
unless it changes documentation only:

| Job | Tests |
| --- | --- |
| Linux with GCC 13 and 14, Clang 18 and 20 | preset `ci`, with object-testfiles; with GCC 13, a missing tool is an error |
| Linux i386, arm64, `-O0`, LTO | all but the files of other tools; a missing tool is an error. The programs for other systems only with 64 bits |
| ThreadSanitizer | the tests with threads: `libstacktrail.threads.test`, `libstacktrail-cpp-tests.threads` |
| musl | in Alpine, for x86-64 and i386, without `dwz` and the programs for other systems of Clang and MinGW |
| macOS, Windows (UCRT64, CLANGARM64) | on the real system |
| FreeBSD, OpenBSD, NetBSD, DragonFly BSD | in virtual machines, by the workflow `bsd.yml`, which is not required for a merge |
| presets | `asan` (a missing tool is an error), `shared`, `multi`, `tidy` |
| rationale | the three statements of each test |

Fuzzing runs every night. GitHub often has no free macOS machine; a cancelled macOS job
does not fail the build, but then macOS was not tested.

## When a test fails {#failure}

| Observation | Likely cause |
| --- | --- |
| all tests of the own program fail, the crafted ones pass | walking the stack, or the program has no debug information; on macOS `dsymutil` is missing |
| only a variant `alloc` fails | an error path: a missing check after an allocation, or a read behind the end of a file. Run it with the preset `asan` |
| only `-O2` or LTO fails | the compiler inlined or merged functions; the test may expect too much |
| `foreign_program` fails after a compiler update | compare with `llvm-symbolizer -i -f -e <program> <address>`. If it says the same as the library, the compiler writes something else |
| `foreign_program` reports `expected:` and `found:` | the program was changed without its expected files, or the library finds something else |
| `object_testfiles` fails | the clone has another commit, or the reader changed |
| a test hangs | an endless loop in a damaged file. CTest stops it after 300 seconds; for less, set `TIMEOUT` in `libstacktrail-test-functions.cmake` |
