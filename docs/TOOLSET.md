# Toolset

The versions of the toolchain and the platforms that this project supports. It
follows the [toolset of the template](https://dirkjink.github.io/cmake-canonical/spec/toolset/),
which has the rules (TOOL-1 to TOOL-7). The tables here hold the versions of
this project.

A version counts as supported only if it was run
([TOOL-1](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-1)). The
*Tested* columns list exactly the versions that were run, in December 2026: in
CI, or locally on Ubuntu 24.04 where a table says so. "Or newer" means that
nothing is known to speak against a newer version. A *Lower bound shown by*
entry is the test result, or the documented fact, that sets the lower bound.

## Platforms {#platforms}

[TOOL-2](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-2). Linux is
the preferred platform; [decision 0001](decisions/0001-adopt-cmake-canonical.md)
adds the others.

| Platform | Architecture | Tested | Object format | Notes |
| --- | --- | --- | --- | --- |
| Ubuntu 24.04 LTS (glibc 2.39) | x86-64, i386, arm64 | 24.04.5 | ELF | The reference platform. x86-64 also with `-O0`, link time optimization and the sanitizers |
| Alpine (musl) | x86-64, i386 | 3.23.8, musl 1.2.5 | ELF | Without the tests that need dwz, which Alpine 3.23 has no package of |
| Windows, MSYS2 UCRT64 | x86-64 | Windows Server 2025 (10.0.26100) | PE/COFF | Debug files found by `.gnu_debuglink` are not supported |
| Windows, MSYS2 CLANGARM64 | arm64 | Windows 11 (10.0.26200) | PE/COFF | As above |
| macOS | arm64 | 15.8.3 | Mach-O | All tests passed. GitHub often has no free runner, so not every commit is tested; the [runs on `master`](https://github.com/dirkjink/stacktrail/actions/workflows/build.yml?query=branch%3Amaster) show which ones |

The BSDs are tested on x86-64 in virtual machines, by a
[workflow of its own](https://github.com/dirkjink/stacktrail/actions/workflows/bsd.yml). It is
not a required check, so look at its result. Tests whose tools a system does not have are
left out.

| System | Tested | Compiler | Unwinder that the C compiler needs in addition |
| --- | --- | --- | --- |
| FreeBSD | 14.4 | Clang 19.1.7 | none |
| OpenBSD | 8.0 | Clang 22.1.6 | `c++abi` and `pthread` |
| NetBSD | 11.0 | GCC 12.5.0 | none; `gcc_s` with Clang |
| DragonFly BSD | 6.4.2 | GCC 12.4.0 from the packages | none |

On OpenBSD, a backtrace from a signal handler ends at the handler.

CMake finds these libraries itself. Before 8.0, OpenBSD has no `getexecpath()`: a program
must then give its own path to `stacktrail_create_state()`, and `libstacktrail-cpp` finds no
names.

Not tested: targets with FDPIC, and big-endian hosts. There is code for
them, and the tests read small big-endian debug information on Linux, but no
program was run there.

Not supported:

- AIX, HP-UX, OS/2 and MS-DOS, see
  [decision 0002](decisions/0002-platforms-and-consumers.md).
- s390x (IBM Z). There is no code specific to it, it was never tested, and no
  tests are planned.

## Build tools {#build-tools}

[TOOL-3](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-3),
[TOOL-4](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-4).

| Tool | Supported | Tested | Lower bound shown by |
| --- | --- | --- | --- |
| CMake | 3.28 or newer (policies up to 4.4) | 3.28.3 (local), 3.31.6, 4.1.3, 4.5.1 | `cmake_minimum_required(VERSION 3.28...4.4)` |
| CMake for the `tidy` preset | 3.30 or newer | 3.28.3 (local, fails), 3.30.0 (local), 3.31.6, 4.5.1 (local) | Before 3.30, `GenerateExportHeader` writes `#if 0` without `NOLINT`, which clang-tidy reports |
| CMake presets schema | 6 | 6 | Workflow presets (`cmake --workflow`) |
| Ninja | 1.11 or newer | 1.11.1 (local), 1.13.2; samurai 1.2 on Alpine | Not determined; 1.11 is the bound of the template |
| Make | – | the one of macOS 15 | Only the macOS job uses it; the presets need Ninja |
| vcpkg | the tested version only | tool 2026-11-30, registry commit `0e54c56` | Not determined. Only the presets use it; no dependency comes from there |
| Git | 2.43 or newer | 2.43.0 (local), 2.56.1 | Not determined below |

## Compilers {#compilers}

[TOOL-5](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-5). The code
is C17 without compiler extensions, but uses built-in functions and
attributes of GCC and Clang.

| Compiler | Supported | Tested | Notes |
| --- | --- | --- | --- |
| GCC | 13 to 16 | 13.3.0, 14.2.0, 15.2.0 (Alpine), 16.2.0 (UCRT64) | 13 is the compiler of the reference jobs |
| Clang | 18, 20, 23 | 18.1.3, 20.1.2, 23.1.7 (CLANGARM64) | The versions between them were not run |
| Apple Clang | 17, see [macOS](#platforms) | 17.0.0 | Xcode 16.4 |
| MSVC, and Clang for MSVC (clang-cl) | not supported | – | `private/platform_config.h` stops the build with an error |

The library [unwindtrail](decisions/0005-unwindtrail.md), which walks the stack, is C23
and needs GCC 13 or Clang 18. With an older compiler, and on systems that it does not know,
stacktrail uses the unwinder of the compiler directly. That is tested in CI on i386, and was tested
with GCC 12.2 (local, Debian 12).

Older compilers may work, since the code needs nothing newer than C17, but none
was tested.

## Code quality tools {#code-quality-tools}

[TOOL-6](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-6). The
template was tested with more versions of these tools; here only the ones that
CI uses were run.

| Tool | Supported | Tested | Notes |
| --- | --- | --- | --- |
| clang-format | 20 | 20.1.2 | |
| clang-tidy | 20 | 20.1.2 | Another version can report other findings |
| codespell | the pinned version | 2.4.3 | `.github/requirements.txt` |
| reuse | the pinned version | 6.3.0 | `.github/requirements.txt` |
| libFuzzer (preset `fuzz`) | Clang 20 | 20.1.2 (local) | Ubuntu: `libclang-rt-20-dev`. The workflow `fuzz.yml` runs each target every night |
| AddressSanitizer, UndefinedBehaviorSanitizer (preset `asan`) | GCC 13 | 13.3.0 | |
| ThreadSanitizer | GCC 13 | 13.3.0 | Only the test with threads |

## Tools of the unit tests {#test-tools}

Without one of these, the tests that need it are left out, and the
configuration names it. With `LIBSTACKTRAIL_REQUIRE_ALL_TESTS=ON`, a missing one
is an error. The library itself needs none of them.

| Tool | For | Tested |
| --- | --- | --- |
| `sh` | scripts that process a test program | the one of each platform |
| `objcopy`, `readelf`, `nm` (GNU Binutils) | separate, stripped and compressed debug information | 2.42, 2.45.1 (Alpine), 2.47 (UCRT64); LLVM 23.1.7 (CLANGARM64) |
| `strip` (GNU Binutils) | a release of the program for other systems, on 64-bit Linux | 2.42 |
| `xz` | `.gnu_debugdata` | 5.4.5 (local) |
| `dwz` | `.gnu_debugaltlink` | 0.15 |
| `dsymutil` | `.dSYM` directories on macOS | Xcode 16.4 |
| `clang`, `ld64.lld` with `ld.lld`, `llvm-nm`, `llvm-strip`, `dsymutil` (LLVM) | programs for other systems, on 64-bit Linux | 18.1.3, 20.1.2 |
| `x86_64-w64-mingw32-gcc`, `-nm` and `-strip` | a Windows program of GCC, on 64-bit Linux | 13 |

The development files of zlib, zstd and liblzma belong to this list too: the tests
of the decompressors compare with these libraries. They must be those of the target,
for example `zlib1g-dev:i386` for a 32-bit build.

The tests `libstacktrail.foreign_program.test.*` build one small program for
Linux (x86-64, arm64, RISC-V, 32-bit x86 and Arm), macOS (x86-64, arm64) and
Windows (x86-64, arm64, 32-bit x86), and look all of its addresses up. Each system
gets it with debug information, as a release without, and as a release after
`strip`: the lookups must find lines, only function names, and nothing. The expected
output is in `libstacktrail/tests/data/foreign-program/`. So changes
to the readers of Mach-O and PE/COFF can be tested on Linux. The program needs no
libraries of these systems. On Ubuntu 24.04:

```sh
sudo apt-get install clang-20 lld-20 llvm-20 gcc-mingw-w64-x86-64
```

Clang before 19 writes unusable line tables in DWARF 5 for Windows; with it, the
Windows programs have DWARF 4 only.

The tests `libstacktrail.object_testfiles.test.*` look addresses up in files that
other tools built: the programs, libraries and debug files of
[object-testfiles](https://github.com/gimli-rs/object-testfiles). That repository
has no license, so its files are not part of this one. The tests are left out
unless a clone is named, by the environment variable or the CMake option
`LIBSTACKTRAIL_OBJECT_TESTFILES_DIR`:

```sh
git clone https://github.com/gimli-rs/object-testfiles.git <dir>
git -C <dir> checkout 45bbe3a8a29928fb220942dcf4b56e48622bac6a
LIBSTACKTRAIL_OBJECT_TESTFILES_DIR=<dir> cmake --workflow --preset ci
```

The expected output is in `libstacktrail/tests/data/object-testfiles/`, one file
for each input. The tests need a 64-bit little-endian target other than macOS
and Windows. CI runs them with the commit above.

## Documentation tools {#documentation-tools}

[TOOL-7](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-7). The Python
tools are pinned by hash in `.github/docs-requirements.txt` and
`.github/mkdocs-requirements.txt`.

| Tool | Supported | Tested | Notes |
| --- | --- | --- | --- |
| Doxygen | 1.9.8 or newer | 1.9.8 | `libstacktrail/cmake/libstacktrail-api-docs.cmake` asks for it |
| gcovr | the pinned version | 8.9 | |
| Zensical | the pinned version | 0.1.7 | Builds and publishes the site |
| MkDocs Material | the pinned version | 9.8.3 | Builds the same `mkdocs.yml` as a check only |

## Changing a version {#changing}

Change a table only together with a run that proves the entry: the matrix in
`.github/workflows/build.yml` for a compiler or platform, a local run of the
preset otherwise. Dependabot updates the Python tools; the pull request that
does so also changes the version here.
