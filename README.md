# stacktrail

<!-- master is checked at night, so a new commit has no result until then.
     The build badge shows the required check "Build" on master, not the
     workflow: a macOS job that gets no runner fails the workflow while
     "Build" only warns about it (build.yml, job "build"). -->
[![Build](https://img.shields.io/github/check-runs/dirkjink/stacktrail/master?nameFilter=Build&label=Build)](https://github.com/dirkjink/stacktrail/actions/workflows/build.yml?query=branch%3Amaster)
[![CodeQL](https://github.com/dirkjink/stacktrail/actions/workflows/codeql.yml/badge.svg?branch=master)](https://github.com/dirkjink/stacktrail/actions/workflows/codeql.yml)
[![Docs](https://github.com/dirkjink/stacktrail/actions/workflows/docs.yml/badge.svg?branch=master)](https://dirkjink.github.io/stacktrail/)
[![Coverage](https://dirkjink.github.io/stacktrail/coverage/badge.svg)](https://dirkjink.github.io/stacktrail/coverage/)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/dirkjink/stacktrail/badge)](https://scorecard.dev/viewer/?uri=github.com/dirkjink/stacktrail)
[![License](https://img.shields.io/badge/License-BSD--3--Clause-blue.svg)](LICENSE)
[![C17](https://img.shields.io/badge/C-17-00599C?logo=c&logoColor=white)](https://en.cppreference.com/w/c/17)

A C library that may be linked into a C/C++ program to produce symbolic backtraces.

This is a modernized fork of [ianlancetaylor/libbacktrace](https://github.com/ianlancetaylor/libbacktrace), the
original repository, called "upstream" below: with additional bug fixes, built with CMake and arranged after the
template [cmake-canonical](https://github.com/dirkjink/cmake-canonical). It is not an official libbacktrace release and
not a drop-in replacement. Most of the code is the work of Ian Lance Taylor and the libbacktrace contributors.

The fork was called libbacktrace too, until 2026-12-26. It has a name of its own so that both libraries can be used in
one program: [why it was renamed](docs/decisions/0003-rename-to-stacktrail.md).

## Supported systems and formats

| Operating system | Architectures tested | Object file format |
| --- | --- | --- |
| Linux with glibc | x86-64, i386, arm64 | ELF |
| Linux with musl (Alpine) | x86-64, i386 | ELF |
| macOS | arm64 | Mach-O |
| Windows (MinGW, for example MSYS2) | x86-64, arm64 | PE/COFF |
| FreeBSD, OpenBSD, NetBSD, DragonFly BSD | x86-64 | ELF |

CI runs the tests on all of these, on the BSDs in virtual machines. The [toolset](docs/TOOLSET.md#platforms) lists the
tested versions, the compilers and the limits of each system.

| Format | What the library reads |
| --- | --- |
| DWARF | Versions 2 to 5; no split DWARF (`.dwo` files) |
| ELF | 32 and 64 bit; debug information compressed with zlib or zstd; separate debug files, found by build ID or `.gnu_debuglink`; `.gnu_debugaltlink` (dwz) and `.gnu_debugdata` (MiniDebugInfo) |
| Mach-O | 32 and 64 bit, universal files, `.dSYM` directories |
| PE/COFF | PE32 and PE32+, with DWARF inside the file; no separate debug files |

Without debug information, the library takes the function names from the symbol table, if there is one.

Not supported: MSVC and its PDB files, AIX (XCOFF), HP-UX, OS/2, MS-DOS and s390x.

## Quick start

Build, test and install the library; it needs CMake 3.28 or newer and a C17 compiler ([tested versions](docs/TOOLSET.md)):

```sh
git clone --recurse-submodules https://github.com/dirkjink/stacktrail.git && cd stacktrail

cmake -S external/unwindtrail/libunwindtrail -B build/libunwindtrail -DCMAKE_BUILD_TYPE=Release -DLIBUNWINDTRAIL_BUILD_TESTS=OFF
cmake --build build/libunwindtrail
cmake --install build/libunwindtrail --prefix <prefix>

cmake -S libstacktrail -B build/libstacktrail -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/libstacktrail
ctest --test-dir build/libstacktrail
cmake --install build/libstacktrail --prefix <prefix>
```

The first library, [unwindtrail](https://github.com/dirkjink/unwindtrail), walks the stack. It needs GCC 13, Clang 18
or newer, and one of [its systems](https://github.com/dirkjink/unwindtrail#unwindtrail), among them all of the table above.
Leave it out elsewhere: stacktrail then uses the unwinder of the compiler directly
([decision 0005](docs/decisions/0005-unwindtrail.md)).

Or install it with vcpkg: the [vcpkg registry of dirkjink](https://github.com/dirkjink/vcpkg-registry) has the ports
`libstacktrail` and `libstacktrail-cpp`, for Linux, macOS, and Windows with MinGW. The
[usage guide](docs/usage.md#install-it-with-vcpkg) shows the setup.

Use it in a CMake project:

```cmake
find_package(libstacktrail 1.0 CONFIG REQUIRED)
target_link_libraries(app PRIVATE stacktrail::stacktrail)
```

Your program needs C99 or newer, or C++. Link the library statically, which is the default: it is small. A shared library
can be built with `-DBUILD_SHARED_LIBS=ON`, but its ABI may change with every version: rebuild your program after an
update.

A short example of how to use the library:

```c
#include <libstacktrail/stacktrail.h>

static struct stacktrail_state *state;

static void load_config(const char *path) {
  FILE *file = fopen(path, "r");
  if (file == NULL) {
    fprintf(stderr, "cannot open %s\n", path);
    stacktrail_print(state, 0, stderr);
    return;
  }
  fclose(file);
}

int main(void) {
  state = stacktrail_create_state(NULL, STACKTRAIL_FLAG_THREADED, NULL, NULL);
  load_config("missing.conf");
  return 0;
}
```

Create the state once at the start and keep it; the function that detects an error then only prints the backtrace.
`stacktrail_print()` writes one line per frame, in the format of the sanitizers of GCC and Clang (such as
AddressSanitizer). Compiled with `-g`, the program prints:

```text
cannot open missing.conf
    #0 0x64653681c566 in load_config /home/user/main.c:9
    #1 0x64653681c5ad in main /home/user/main.c:17
    #2 0x753d4aa2a1c9 in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58
    #3 0x753d4aa2a28a in __libc_start_main_impl ../csu/libc-start.c:360
    #4 0x64653681c434 in _start+0x24 (/home/user/main+0x1434)
```

The last frame has no debug information, so it shows the symbol and the offset in it, and the file with the address there.

**C++ programs** can use the second library, [`libstacktrail-cpp`](libstacktrail-cpp/README.md), instead. It has the
interface of `std::stacktrace` from C++23, but needs only C++17, and it shows inlined functions too:

```cpp
#include <libstacktrail-cpp/stacktrace.hpp>

std::cerr << stacktrail::stacktrace::current();
```

It is built and installed like the C library, after it, and linked as `stacktrail::stacktrail-cpp`.
[Decision 0004](docs/decisions/0004-library-for-cpp.md) compares it with `std::stacktrace` of GCC.

The [usage guide](docs/usage.md) shows how to print backtraces, handle crashes and ship without debug information.

For work on the library itself, the presets add the compiler warnings, the sanitizers and clang-tidy. They need
[vcpkg](https://dirkjink.github.io/cmake-canonical/guide/vcpkg/), although no dependency comes from there:

```sh
export VCPKG_ROOT=~/vcpkg
cmake --workflow --preset ci                         # static, Release, all tests
cmake --preset tidy && cmake --build --preset tidy   # clang-tidy
```

The object file format follows the target. `-DLIBSTACKTRAIL_PLATFORM=<elf|macho|pecoff|unknown>` chooses another
one; the library then cannot read its own program, and `STACKTRAIL_SUPPORTED` is 0.

The [testing guide](docs/testing.md) explains the tests: how to run them, what they cover, and how to add one.

### Coming from libbacktrace

- The build system is CMake; `configure` and `make` are gone.
- All names have a new prefix; the parameters are unchanged. There are no aliases for the old names.

  | libbacktrace | stacktrail |
  | --- | --- |
  | `<backtrace.h>` | `<libstacktrail/stacktrail.h>` |
  | `<backtrace-supported.h>` | `<libstacktrail/stacktrail_supported.h>` |
  | `backtrace_full()`, `struct backtrace_state`, … | `stacktrail_full()`, `struct stacktrail_state`, … |
  | `BACKTRACE_SUPPORTED`, … | `STACKTRAIL_SUPPORTED`, … |
  | `-lbacktrace` | `-lstacktrail` |

- `stacktrail_print()` writes one numbered line per frame, like the sanitizers of GCC and Clang, not two lines.
- AIX (XCOFF), HP-UX, OS/2 and MS-DOS are no longer supported.

## About the library

libbacktrace, from which this library comes, was initially written by
Ian Lance Taylor <iant@golang.org>.

The stacktrail library may be linked into a program or library and
used to produce symbolic backtraces.
Sample uses would be to print a detailed backtrace when an error
occurs or to gather detailed profiling information.

In general the functions provided by this library are async-signal-safe,
meaning that they may be safely called from a signal handler.
The exceptions are `stacktrail_print()` and
`stacktrail_print_demangled()`, which call `fprintf()`.
That said, on systems that use `dl_iterate_phdr`, such as GNU/Linux,
the first call to a stacktrail function will call `dl_iterate_phdr`,
which is not in general async-signal-safe.  Therefore, programs
that call stacktrail from a signal handler should ensure that they
make an initial call from outside of a signal handler.
Similar considerations apply when arranging to call libstacktrail
from within malloc; `dl_iterate_phdr` can also call malloc,
so make an initial call to a stacktrail function outside of
malloc before trying to call stacktrail functions within malloc.

The stacktrail library is provided under a BSD license (BSD-3-Clause).
See [LICENSE](LICENSE) for the exact license text.

The public functions are declared and documented in the header file
`<libstacktrail/stacktrail.h>`.

Building stacktrail generates the header file
`<libstacktrail/stacktrail_supported.h>`, which a user of the library may use
to determine whether backtraces will work.
See `libstacktrail/libstacktrail/stacktrail_supported.h.in` for the macros that
it defines.

The [supported systems and formats](#supported-systems-and-formats) are listed above.
Programs must be built with GCC or Clang, on Windows for example those of
MSYS2. MSVC is not supported: it has another way to walk the stack, and writes
its debugging information to PDB files.
The code for targets with the FDPIC ABI is not tested.
The library is written to make it straightforward to add support for
other object file and debugging formats.

The library walks the stack with [unwindtrail](https://github.com/dirkjink/unwindtrail), or, where that is not
available, directly with the C++ unwind API defined at
https://itanium-cxx-abi.github.io/cxx-abi/abi-eh.html
This API is provided by GCC and clang. `-DLIBSTACKTRAIL_UNWINDER=<auto|unwindtrail|compiler>` chooses one of the two.

## Layout

```
.
├── CMakeLists.txt            # composes the packages, nothing else
├── CMakePresets.json         # includes the policy; the preset docs with the packages' options
├── CMakePresets.policy.json  # build policy: warnings, static/shared, tidy, asan
├── vcpkg.json                # vcpkg manifest (no dependencies)
├── external/unwindtrail/     # submodule: the library that walks the stack
├── CONVENTION.md             # the most important conventions on one page, with their rule IDs
├── CONTRIBUTING.md  SECURITY.md  LICENSE  LICENSES/  REUSE.toml
├── docs/                     # start page of the docs site, decision records, reports on upstream
├── libstacktrail-cpp/         # the package for C++, built on libstacktrail
└── libstacktrail/             # the package of the C library
    ├── libstacktrail/         # sources, headers and unit tests (*.test.c) side by side
    │   ├── elf/              # one directory per object file format, chosen by LIBSTACKTRAIL_PLATFORM:
    │   ├── macho/            #   ELF, Mach-O (macOS), PE/COFF (Windows), and "unknown"
    │   ├── pecoff/           #   for a target without a known format
    │   ├── unknown/
    │   ├── private/          # headers that are never installed
    │   └── testing/          # code shared by the unit tests
    ├── cmake/                # configure checks, unit tests, package configuration
    ├── tests/                # functional tests, against the public API only
    └── tools/                # scripts of the unit tests
```

The rules behind it are in the [specification of the template](https://dirkjink.github.io/cmake-canonical/spec/).
[Decision 0001](docs/decisions/0001-adopt-cmake-canonical.md) records where this project differs from it and why. The
docs site, with the test evidence, the coverage report and the API reference, is published at <https://dirkjink.github.io/stacktrail/>.

## Branches

All three branches are permanent.

| Branch | Content | Build system and directories |
|---|---|---|
| `master` | The modernized project, with the bug fixes of `upstream-fixes`; main branch of this fork | CMake, new |
| [`upstream-master`](https://github.com/dirkjink/stacktrail/tree/upstream-master) | Unmodified copy of the upstream `master` branch; points to its head | Original |
| [`upstream-fixes`](https://github.com/dirkjink/stacktrail/tree/upstream-fixes) | Upstream plus reviewed bug fixes; closed, new fixes are made only on `master`. Described in its [BRANCH.md](https://github.com/dirkjink/stacktrail/blob/upstream-fixes/BRANCH.md) | Original |

- For the original, unmodified library, use upstream itself or `upstream-master`.
- For the original build system with additional bug fixes, use `upstream-fixes`. It gets no new fixes since 2026-12-25.
- For the modernized project, use `master`.

Copies of the documents of `upstream-fixes` are in [docs/upstream](docs/upstream/upstream-fixes.md): the fixes, and the
assessment of the open upstream [pull requests](docs/upstream/pull-requests.md) and
[issues](docs/upstream/issues.md).

**Using `std::stacktrace` of GCC?** It contains a copy of
[libbacktrace](https://github.com/ianlancetaylor/libbacktrace). The report
[Which libbacktrace problems found by Stacktrail also affect GCC's std::stacktrace?](https://github.com/dirkjink/stacktrail/blob/upstream-fixes/GCC-STACKTRACE.md)
compares them with GCC 12.1 to 16.2. Eight were observed in a C++ program with GCC 14.2, such as wrong paths and missing
names for libraries that are loaded after the first lookup. They are fixed in stacktrail; the last one needs glibc 2.35
or newer. For the other findings, only the source code was compared.

### Staying in sync with upstream

1. `upstream-master` follows the upstream `master` branch commit by commit. It should always point to the head of that
   branch, and so documents the current state of upstream. No changes are made there, not even to its README.
2. New upstream changes are ported from `upstream-master` to `master`. Files, formatting and names differ, so most
   changes cannot be merged automatically: they are applied by hand, one upstream commit at a time, and the commit
   message names the upstream commit.

To check whether `upstream-master` is up to date, compare the two commit hashes. They must be the same:

```sh
git ls-remote https://github.com/ianlancetaylor/libbacktrace.git refs/heads/master
git ls-remote https://github.com/dirkjink/stacktrail.git refs/heads/upstream-master
```

To update it:

```sh
git fetch https://github.com/ianlancetaylor/libbacktrace.git master
git switch upstream-master
git merge --ff-only FETCH_HEAD
git push origin upstream-master
```

`--ff-only` never creates a merge commit: if the two branches have diverged, the command fails. Afterwards, compare the
hashes again.
