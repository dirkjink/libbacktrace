# Code & Defect Analysis — libbacktrace

1. Identification of the codebase
   - **Repository** `https://github.com/dirkjink/libbacktrace.git`
   - **Commit (full object ID, SHA-1)** `bed6ba7d80a7f1b3d497390bb60969cc97f862b7`
   - **Reference** `refs/heads/master`, no tag
   - **Working tree** Clean before report creation: no staged, unstaged, deleted, renamed or untracked files. Ignored: `.cache/`, `build/`, `.github/scripts/__pycache__/`. No submodules
2. Scope of the analysis
   - **Scope root and targets** `./libbacktrace/`, library target `libbacktrace` (static and shared), its unit tests, fuzz targets and package test
   - **Included** All C sources, headers, test code, CMake files and test scripts of the package; `./docs/usage.md`, `./docs/testing.md` and `./.github/workflows/build.yml` as evidence for contracts and configurations
   - **Excluded** Contents of the fuzz corpus `./libbacktrace/fuzz/corpus/`, generated API documentation, scripts of the repository in `./.github/scripts/`, security and exploitability assessment
   - **Test-scope variant** (a) — tests included. Assumption: the request named the whole project and excluded nothing
3. Analysis environment & tools
   - **Target environment** Hosted C17 (`c_std_17`, compiler extensions off, `_GNU_SOURCE`; `_DARWIN_C_SOURCE` on Apple). Object formats ELF, Mach-O, PE/COFF and XCOFF; LP64, LLP64 and ILP32; little and big endian. s390x is not supported
   - **Build system** CMake with presets and Ninja; vcpkg toolchain in the presets. Local host, not used for a build: GCC 13.3.0, CMake 4.5.1, Ninja 1.11.1, GNU ld 2.42, glibc 2.39, x86_64 Linux
   - **Analyzed build** All configurations by source, no single binary. Main reference: preset `ci` (Release, static), plus `asan`, `shared`, `multi` and the choice between `mmap.c`/`mmapio.c` and `alloc.c`/`read.c`
   - **Configuration evidence** `./libbacktrace/CMakeLists.txt`, `./CMakePresets.policy.json`, `./libbacktrace/cmake/`, `./.github/workflows/build.yml`, CI logs
   - **Analysis tools used** Manual source review, text search, Git, inspection of existing CI logs, of a local coverage report and of object files from earlier builds
4. Placement & output
   - **Working directory (workdir)** `/home/dirk/IdeaProjects/libbacktrace`
   - **Report output path** `./docs/assessment/DEFECT_ANALYSIS-2026-12-25T21-46-46.md` (CET, UTC+01:00)
   - **Scope root relative to the workdir** `./libbacktrace/`
   - **Finding locations** relative to the workdir, such as `./libbacktrace/libbacktrace/print.c:84`

## 1. Executive summary

The library is in good condition: the review found no Critical and no High defect, and none on the usual path, an intact 64-bit ELF program with DWARF. It confirmed 55 items, 28 of them runtime defects, and leaves 6 open questions; 11 items are rated Medium, 44 Low. Most runtime defects need a damaged file, a 32-bit target, or a system that CI covers only in part. The most important ones for users are lost symbols when only the debug information is unusable (finding 3), truncated addresses in the output on 64-bit Windows (finding 6), and DLLs that stay unknown when they are loaded during the first lookup (finding 5). Two missing range checks can crash the program with a damaged file on 32-bit systems or with the PE/COFF reader on `mmap()` (findings 1 and 2). The recurring cause is arithmetic with sizes from files in a type that is too narrow. One open question has a High potential: a Windows plugin with its own copy of the library can crash the program after it is unloaded (question 56). The analysis is static; nothing was built or executed for it, and AIX, the BSDs and 32-bit systems other than i386 have no test run at all.

**Test verdict (variant a)**

- **How reliably would the suite detect concrete regressions?** Very well for names, files and lines on Linux, for all four formats: crafted files, real programs of several compilers and exact expected results complement each other, and assertions stay active in Release builds. Less well for lost debug information inside functions (finding 8) and for defects that depend on the configuration: 32-bit arithmetic, the loader of Windows, and signal handlers (findings 9 and 43).
- **How well do unit, integration and system tests cover the score-4/5 files?** Unit tests with crafted files reach all readers, including damage at every byte and failing allocations, but only for single files (finding 11). Integration tests are strong on Linux. On macOS and Windows they cover the main path. This means that the parsing is well protected, and the interplay with a second file, other modules and other threads less so.
- **Which gaps or misleading results matter most?** Demonstrated by CI logs: the 32-bit job passes without comparing the decoders with the original libraries, although it asks for all tests (finding 9), and the sanitizers never run the tests with `dwz` and MinGW (finding 52). Demonstrated by reading: the test of foreign programs skips frames without a file (finding 8). Missing evidence: damaged compressed sections (finding 10).

## 2. Scope & methodology

**Depth.** 104 files were ranked, without test data: 99 read in full, 5 not reviewed (text and settings only). All 25 files with score 4 or 5 were read in full. "Read in full" means by the main pass or by one of six separate review passes (AI subagents). Each candidate was then checked again in the main pass at the cited source lines, and those without a feasible path were dropped. Two coverage gaps rest partly on an existing coverage report; this is stated there.

**Technical context**

- **Dialect and ABI.** C17 without compiler extensions as language mode, but with GCC/Clang built-ins and attributes; atomics by `__atomic` and `__sync` built-ins.
- **Ownership.** A state is never released, by documented design. Views stay mapped if stored data points into them. Memory that stays with the state is not reported as a leak.
- **Error handling.** Functions return 0 and report through a callback. The public functions promise at least one callback, `backtrace_syminfo()` exactly one after the first use.
- **Concurrency.** Optional, by the flag THREADED: lists that only grow, compare and swap, lazily read units. On Windows, the loader additionally calls the library.
- **Persistence.** The library only reads files.

**Not reported, because decided or documented:** separate debug files on Windows (upstream #173), dSYM of app bundles on macOS (#126), modules loaded later on ELF and macOS, names of unloaded modules, the byte order of the host, no fuzz targets for Mach-O, PE/COFF and XCOFF.

**Evidence from tools**

| Check | Configured | Executed | Result |
|---|---|---|---|
| Build and tests on Linux (GCC 13 and 14, Clang 18 and 20, i386, arm64, -O0, LTO, musl) | yes | CI run 51842142854 for the analyzed commit | success; limited by finding 9 |
| Windows (UCRT64, CLANGARM64) | yes | same run | success |
| AddressSanitizer and UndefinedBehaviorSanitizer (preset `asan`) | yes | same run | success; limited by finding 52 |
| ThreadSanitizer, the test with threads | yes | same run | success |
| clang-tidy, reproducible builds, platform switches, installed package | yes | same run | success |
| macOS 15 | yes | not for this commit: cancelled, no runner | unknown; last passed for pull request 17 |
| CodeQL | yes | run 51842142817 for the analyzed commit | success |
| Fuzzing, four targets | yes, nightly | run 51763682491 for the older commit `5b1df70` | success |
| AIX, BSD, big-endian host, 32-bit system with 64-bit `off_t` | no | no | — |
| Local builds, tests or reproductions for this analysis | — | no, not authorized | — |

**Risk paths and their tests.** The evidence is the reading of the tests, not a run of its own.

| Risk path and condition | Covering test and location | Asserted result | Search scope and endpoint |
|---|---|---|---|
| `./libbacktrace/libbacktrace/elf/elf.c:6239`, damaged ELF file | `./libbacktrace/libbacktrace/elf/elf.test.c:909` | the lookup ends, results are readable | tests of the reader, complete |
| `./libbacktrace/libbacktrace/elf/elf.c:6576`, sum wraps with 32-bit `size_t` | no test found within the searched scope | unknown | tests of the reader, `0x80000000`, CI targets |
| `./libbacktrace/libbacktrace/elf/elf.c:4726`, damaged compressed section | no test found within the searched scope | unknown | all tests, `SHF_COMPRESSED` |
| `./libbacktrace/libbacktrace/elf/elf.c:6908`, unusable DWARF with intact symbols | no test found within the searched scope | unknown | all tests, `syminfo` with damaged DWARF in the main file |
| `./libbacktrace/libbacktrace/pecoff/pecoff.c:273`, name offset outside the table | damage in the variant with `read.c` only, `./libbacktrace/libbacktrace/pecoff/pecoff.test.c:192` | the lookup ends | tests of the reader, complete |
| `./libbacktrace/libbacktrace/pecoff/pecoff.c:932`, DLL loaded later | `./libbacktrace/libbacktrace/pecoff/pecoff_dll.test.c:1` | name and line of a function in the DLL | tests of the reader, complete; no second thread |
| `./libbacktrace/libbacktrace/macho/macho.c:739`, universal file | `./libbacktrace/libbacktrace/macho/macho.test.c:239` | right part, three damaged headers | tests of the reader, complete |
| `./libbacktrace/libbacktrace/xcoff/xcoff.c:1567`, loaded modules and archives | `./libbacktrace/libbacktrace/xcoff/xcoff.test.c:556` | names and errors of crafted modules | tests of the reader, complete |
| `./libbacktrace/libbacktrace/dwarf.c:2524`, deep nesting | no test found within the searched scope | unknown | all tests, `nested`, `depth` |
| `./libbacktrace/libbacktrace/dwarf.c:4515`, two threads read one unit | `./libbacktrace/libbacktrace/threads.test.c:1` | right frames in every thread | `threads.test.c`; no failing allocation |
| `./libbacktrace/libbacktrace/mmap.c:84`, free list and reuse | `./libbacktrace/libbacktrace/mmap.test.c:1` | contents and reuse of blocks | `mmap.test.c`; a failing `munmap()` is not provoked |
| `./libbacktrace/libbacktrace/backtrace.c:112`, interrupted frame | no test found within the searched scope | unknown | all tests, `sigaction`, `raise(` |

**What remains unverified.** No reproduction was attempted. Statements about musl, macOS, Windows and AIX beyond this repository are marked in the findings where they rest on general knowledge.

## 3. Statistics

| Type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 0 | 7 | 21 | 28 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Test defect | 0 | 0 | 2 | 9 | 11 |
| Coverage gap | 0 | 0 | 2 | 11 | 13 |
| Maintainability risk | 0 | 0 | 0 | 3 | 3 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Total** | **0** | **0** | **11** | **44** | **55** |

- **Runtime defects:** 28
- **Open questions**, not counted above: 6
- **Systemic patterns**, not counted above: 5
- "0" means: none found within the reviewed scope. No assessment of tests was left out.

## 4. File-ranking table

All files with score 4 or 5 were reviewed completely, so no limitation follows from this table.

| File | Score | Rationale and portions | Depth |
|---|---:|---|---|
| `./libbacktrace/libbacktrace/dwarf.c` | 5 | Debug information of all formats, lazy reading with threads; all lines | full |
| `./libbacktrace/libbacktrace/elf/elf.c` | 5 | Reader for ELF, separate debug files, three decoders; arithmetic with values of files, ownership of views; all lines, constant tables of the decoders spot-checked | full |
| `./libbacktrace/libbacktrace/fileline.c` | 5 | Initialization, choice of the file, publication between threads | full |
| `./libbacktrace/libbacktrace/macho/macho.c` | 5 | Reader for Mach-O, universal files, dSYM, images of dyld; all lines | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff.c` | 5 | Reader for PE/COFF, list of modules, notification of the loader; all lines | full |
| `./libbacktrace/libbacktrace/private/internal.h` | 5 | Shared state, atomic operations, contracts of all internal functions | full |
| `./libbacktrace/libbacktrace/xcoff/xcoff.c` | 5 | Reader for XCOFF, own line tables, archives; all lines | full |
| `./libbacktrace/cmake/libbacktrace-configure-checks.cmake` | 4 | Selection of sources and tests | full |
| `./libbacktrace/cmake/libbacktrace-unit-tests.cmake` | 4 | Selection of sources and tests | full |
| `./libbacktrace/libbacktrace/backtrace.c` | 4 | Walk of the stack, skipped frames, promised callbacks | full |
| `./libbacktrace/libbacktrace/backtrace.h` | 4 | Public contract | full |
| `./libbacktrace/libbacktrace/dwarf_forms.test.c` | 4 | Main tests of the readers | full |
| `./libbacktrace/libbacktrace/elf/elf.test.c` | 4 | Main tests of the readers | full |
| `./libbacktrace/libbacktrace/foreign_program.test.c` | 4 | New or central test code on which many verdicts depend | full |
| `./libbacktrace/libbacktrace/macho/macho.test.c` | 4 | Main tests of the readers | full |
| `./libbacktrace/libbacktrace/mmap.c` | 4 | Allocator with a lock and a free list, usable in signal handlers | full |
| `./libbacktrace/libbacktrace/mmapio.c` | 4 | Views of files, arithmetic of sizes | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff.test.c` | 4 | Main tests of the readers | full |
| `./libbacktrace/libbacktrace/read.c` | 4 | Views of files, arithmetic of sizes | full |
| `./libbacktrace/libbacktrace/simple.c` | 4 | Walk of the stack, skipped frames, promised callbacks | full |
| `./libbacktrace/libbacktrace/sort.c` | 4 | Sorting without allocation, limit of the depth | full |
| `./libbacktrace/libbacktrace/state.c` | 4 | Creation of the state, flags | full |
| `./libbacktrace/libbacktrace/testing/dwarf_unit.c` | 4 | New or central test code on which many verdicts depend | full |
| `./libbacktrace/libbacktrace/testing/object_file.c` | 4 | New or central test code on which many verdicts depend | full |
| `./libbacktrace/libbacktrace/xcoff/xcoff.test.c` | 4 | Main tests of the readers | full |
| `./libbacktrace/CMakeLists.txt` | 3 | Targets, installation, registration of tests | full |
| `./libbacktrace/cmake/libbacktrace-test-functions.cmake` | 3 | Targets, installation, registration of tests | full |
| `./libbacktrace/libbacktrace/alloc.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/libbacktrace/atomic.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/libbacktrace/backtrace.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/backtrace_supported.h.in` | 3 | Platform flags and public capabilities | full |
| `./libbacktrace/libbacktrace/elf/CMakeLists.txt` | 3 | Targets, installation, registration of tests | full |
| `./libbacktrace/libbacktrace/elf/elf_lzma.test.c` | 3 | Tests of the decoders | full |
| `./libbacktrace/libbacktrace/elf/elf_zlib.test.c` | 3 | Tests of the decoders | full |
| `./libbacktrace/libbacktrace/elf/elf_zstd.test.c` | 3 | Tests of the decoders | full |
| `./libbacktrace/libbacktrace/executable.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/moredata.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/nounwind.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/libbacktrace/object_testfiles.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff_dll.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/posix.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/libbacktrace/print.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/libbacktrace/private/config.h.in` | 3 | Platform flags and public capabilities | full |
| `./libbacktrace/libbacktrace/private/platform_config.h` | 3 | Platform flags and public capabilities | full |
| `./libbacktrace/libbacktrace/skip.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/symtab.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/testing/fuzz_alloc.c` | 3 | Allocators and callbacks of the tests | full |
| `./libbacktrace/libbacktrace/testing/instrumented_alloc.c` | 3 | Allocators and callbacks of the tests | full |
| `./libbacktrace/libbacktrace/testing/testlib.c` | 3 | Allocators and callbacks of the tests | full |
| `./libbacktrace/libbacktrace/threads.test.c` | 3 | Tests of the running program and of special paths | full |
| `./libbacktrace/libbacktrace/unknown/unknown.c` | 3 | Small sources of the library with few branches | full |
| `./libbacktrace/tools/build_foreign_program.sh` | 3 | Scripts that decide what a test sees | full |
| `./libbacktrace/tools/process_test_binary.sh` | 3 | Scripts that decide what a test sees | full |
| `./libbacktrace/tools/run_alloc_test.sh` | 3 | Scripts that decide what a test sees | full |
| `./libbacktrace/fuzz/regression_main.c` | 2 | Replay of the corpus, test of the public package, helper script | full |
| `./libbacktrace/libbacktrace/alloc.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/dwarf.fuzz.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/dwarf.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/elf/elf_lzma.fuzz.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/elf/elf_zlib.fuzz.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/elf/elf_zstd.fuzz.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/error_callback.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/fileline.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/format.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/mmap.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/print.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/private/platform_config.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/private/platform_config_not_included.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/read.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/sort.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/state.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/stripped.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/testing/aix/sys/ldr.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/dwarf_unit.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/fileline_other_directory.c` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/foreign_program/inlined.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/foreign_program/main.c` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/foreign_program/second.c` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/fuzz_alloc.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/instrumented_alloc.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/loaded_module.c` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/object_file.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/testing/testlib.h` | 2 | Declarations and small inputs of the tests | full |
| `./libbacktrace/libbacktrace/unknown/unknown.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/libbacktrace/view.test.c` | 2 | Smaller tests and fuzz targets | full |
| `./libbacktrace/tests/CMakeLists.txt` | 2 | Replay of the corpus, test of the public package, helper script | full |
| `./libbacktrace/tests/basics/driver.c` | 2 | Replay of the corpus, test of the public package, helper script | full |
| `./libbacktrace/tools/install_debuginfo_for_buildid.sh` | 2 | Replay of the corpus, test of the public package, helper script | full |
| `./libbacktrace/.clang-format` | 1 | Constants, text and settings of tools | not reviewed |
| `./libbacktrace/.clang-tidy` | 1 | Constants, text and settings of tools | not reviewed |
| `./libbacktrace/LICENSE` | 1 | Constants, text and settings of tools | not reviewed |
| `./libbacktrace/cmake/libbacktrace-api-docs.cmake` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/cmake/libbacktrace-config.cmake.in` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/cmake/libbacktrace-expect-compile-error.cmake` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/cmake/libbacktrace-fuzz-targets.cmake` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/docs/libbacktrace.dox` | 1 | Constants, text and settings of tools | not reviewed |
| `./libbacktrace/libbacktrace/macho/CMakeLists.txt` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/libbacktrace/pecoff/CMakeLists.txt` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/libbacktrace/private/filenames.h` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/libbacktrace/unknown/CMakeLists.txt` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/libbacktrace/version.h.in` | 1 | Constants, text and settings of tools | not reviewed |
| `./libbacktrace/libbacktrace/xcoff/CMakeLists.txt` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/tests/data/foreign-program/README.md` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/tests/data/object-testfiles/README.md` | 1 | A few lines without decisions, or documentation | full |
| `./libbacktrace/tests/data/` (79 expected results) | 1 | Expected output, read where a finding needed it | skimmed |
| `./libbacktrace/fuzz/corpus/` (37 inputs) | 1 | Binary inputs, names only | not reviewed |

## 5. Findings

### 🔴 Critical

None found within the reviewed scope.

### 🟠 High

None found within the reviewed scope. Question 56 would be High if confirmed.

### 🟡 Medium

- [x] **1.** `./libbacktrace/libbacktrace/elf/elf.c:6576` — Medium · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The end of a debug section is added in `size_t`. Where `size_t` has 32 bits and `off_t` 64, the sum wraps, the common view becomes too small, and the section gets a pointer outside it.
  - **Violated contract or invariant** — Damaged files may give wrong names, but must not lead to a crash: `./docs/testing.md:112` and `:143-144`, and the range check in `./libbacktrace/libbacktrace/private/internal.h:322-330`, which exists because the readers calculate with both values.
  - **Feasible path** — First lookup → `elf_add()` accepts the section (`./libbacktrace/libbacktrace/elf/elf.c:6239-6243`; the limit follows `off_t`, not `size_t`) → the sum wraps (`:6576`, for `.zdebug_*` `:6586`) → one view for all sections (`:6605`) → pointer outside it (`:6654`) → DWARF reader (`:6759`). The PE/COFF reader has the same addition (`./libbacktrace/libbacktrace/pecoff/pecoff.c:852`, use at `:881`).
  - **Trigger and premises** — ILP32 with a 64-bit `off_t`, such as 32-bit musl or the BSDs. Example: `.debug_info` at 0x1000 with 0x10 bytes, and `.debug_str` at 0x80000000 with size 0x80000010. The end of the second is 0x10, so the view has 16 bytes.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Reads far outside the view, probably a crash of the program that wants a backtrace.
  - **Rating rationale** — Needs a damaged file and one group of targets, but the result is a crash instead of an error. The arithmetic is unambiguous.
  - **Fix strategy** — Calculate the end in a type that can hold it, and make the shared range check also refuse what `size_t` cannot hold.

- [x] **2.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:273` — Medium · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The offset of a long section name is compared with `view->len`. With `mmap()` this is the length of the whole mapping including the part before the data, not the size of the string table.
  - **Violated contract or invariant** — As in finding 1; `./libbacktrace/libbacktrace/private/internal.h:141-146` calls `len` the total length of the view, which is no limit for an offset from `data`.
  - **Feasible path** — First lookup → `coff_add()` maps the string table (`./libbacktrace/libbacktrace/pecoff/pecoff.c:743`) → `atoi()` of the name (`:768`) → comparison (`:778`) → `strcmp()` at `:276`. The length and the shifted start come from `./libbacktrace/libbacktrace/mmapio.c:66-77`.
  - **Trigger and premises** — The PE/COFF reader together with `mmap()`: Cygwin, or `LIBBACKTRACE_PLATFORM=pecoff` on Linux, which `./README.md:51` documents. Example with 4 KiB pages: string table at 0xF80 with 0x40 bytes, section name `/3000`. The read is at 0xF80 + 3000 = 6968 of a mapping of 4096 bytes.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Access behind the mapping, usually a crash. Native Windows builds use `read.c`, whose `len` is exact, and are not affected.
  - **Rating rationale** — A damaged file is required. The crafted damage tests use only the variant with `read.c`, so they cannot show it.
  - **Fix strategy** — Compare with the size of the string table, as the names of symbols already are.

- [x] **3.** `./libbacktrace/libbacktrace/elf/elf.c:6908` — Medium · high · Runtime defect · error handling
  - **Symptom → cause** — If the debug information of the main file is unusable, initialization fails as a whole, although its symbol table was read and stored before.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:219-224`: `backtrace_syminfo()` "requires the symbol table but does not require the debug info". For loaded modules the code already keeps the symbols (`./libbacktrace/libbacktrace/elf/elf.c:6874-6877`).
  - **Feasible path** — `backtrace_syminfo()` → `backtrace_initialize()` → `elf_add()` stores the symbols (`./libbacktrace/libbacktrace/elf/elf.c:6441-6443`) → `backtrace_dwarf_add()` fails (`:6759-6764`) → `return 0` (`:6908-6910`) → the state remembers the failure (`./libbacktrace/libbacktrace/fileline.c:361-367`). The Mach-O reader does the same for a single file (`./libbacktrace/libbacktrace/macho/macho.c:1250-1252`).
  - **Trigger and premises** — A program that is not position-independent, or any file with `BACKTRACE_FLAG_FILE_ONLY`; intact symbols; one unit with an unknown DWARF version or a truncated debug section.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No names at all for this state, and the shared libraries are not read either. The same program built as PIE gives names.
  - **Rating rationale** — Common kinds of programs, but unusual debug information. The path is short and was followed completely.
  - **Fix strategy** — Go on with the symbols and the modules if symbols were found, and report the error of the debug information once.

- [x] **4.** `./libbacktrace/libbacktrace/dwarf.c:729` — Medium · medium · Runtime defect · robustness
  - **Symptom → cause** — The limit of 1024 nested entries does not protect small stacks: two recursive functions need several hundred bytes for each level.
  - **Violated contract or invariant** — The comment at `./libbacktrace/libbacktrace/dwarf.c:724-726`: the limit exists because following such data "would use up the stack".
  - **Feasible path** — First lookup → `build_address_map()` → `find_address_ranges()` (recursion at `./libbacktrace/libbacktrace/dwarf.c:2679`); or lookup → `read_unit_code()` → `read_function_entry()` (`:4102`, `:4115`).
  - **Trigger and premises** — Damaged debug information with some hundred opened levels, and a thread with a small stack. In the existing release object for x86-64 the frames have about 576 and 528 bytes, so 1024 levels need more than 500 KiB. `./docs/usage.md:317` recommends an alternate stack of 256 KiB for crash handlers; new threads get 128 KiB with musl and 512 KiB on macOS (general knowledge, not checked here).
  - **Evidence status** — Static argument; the frame sizes were read from an object file of an earlier local build (`ci`, GCC 13).
  - **Impact** — Stack overflow in the program, or in its crash handler, instead of the error "DWARF entries nested too deeply".
  - **Rating rationale** — Only with damaged data, but exactly in the situation the limit was made for. Confidence is limited because the frame sizes were read for one compiler only.
  - **Fix strategy** — Lower the limit so that it fits the smallest supported stack, or walk the entries without recursion.

- [x] **5.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1095` — Medium · high · Runtime defect · concurrency
  - **Symptom → cause** — A DLL that another thread loads during the first lookup stays unknown for good: the list of modules is taken first, and the notification for new ones is registered only after all of them have been read.
  - **Violated contract or invariant** — `./docs/usage.md:508` and `:584`: with the flag THREADED a state reads every DLL that is loaded later.
  - **Feasible path** — First lookup in thread A → list of modules (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1039`) → reading them (`:1049-1073`) → registration (`:1095`). Thread B loads a DLL in between.
  - **Trigger and premises** — Windows, flag THREADED, and a `LoadLibrary()` of another thread while the modules are read. This time grows with the number and size of the DLLs.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No names and lines for this DLL until the program ends; nothing reports it.
  - **Rating rationale** — Realistic for programs that load plugins at their start, limited to one DLL. There is no second list and no retry.
  - **Fix strategy** — Register first and take the list afterwards; then skip modules that were read already.

- [x] **6.** `./libbacktrace/libbacktrace/print.c:84` — Medium · high · Runtime defect · build & portability
  - **Symptom → cause** — `backtrace_print()` converts addresses to `unsigned long`, which has 32 bits on 64-bit Windows. The upper half is lost.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:172` promises the backtrace in a readable format; the address is a `uintptr_t`. 64-bit Windows is supported and built in CI (`./.github/workflows/build.yml:281-282`).
  - **Feasible path** — `backtrace_print()` → `backtrace_full()` → `print_frame()` (`./libbacktrace/libbacktrace/print.c:84`), or `print_symbol()` (`:45`, `:47`).
  - **Trigger and premises** — Every backtrace of a 64-bit Windows program: 0x7ff6a1b21234 is printed as 0xa1b21234.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong addresses in every line. Names, files and lines are right, but the address cannot be given to `addr2line` or compared with a list of modules. The examples in `./docs/usage.md:140`, `:216` and `:218` have the same conversion.
  - **Rating rationale** — Happens always on the platform, but hits the least important part of the output.
  - **Fix strategy** — Print the full width with the matching format macro of `<inttypes.h>`, also in the examples.

- [x] **7.** `./libbacktrace/libbacktrace/fileline.c:194` — Medium · medium · Runtime defect · robustness
  - **Symptom → cause** — Paths on Windows are asked for with the functions for the ANSI code page and in buffers of `MAX_PATH` characters. A path with other characters, or a longer one, cannot be opened.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:101-103`: with NULL for the file name, the library tries the names that the system gives.
  - **Feasible path** — First lookup → `_pgmptr` or `GetModuleFileNameA()` (`./libbacktrace/libbacktrace/fileline.c:194`, `:296`) → `backtrace_open()` fails. For DLLs: `szExePath` (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1060`) and `GetModuleFileNameA()` (`:956`).
  - **Trigger and premises** — A program in a directory whose name does not fit the active code page, for example a user name with Polish letters on a system for Western Europe, without a UTF-8 manifest.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No symbols and no lines for the program; the caller cannot avoid it by passing the name, because `open()` takes the same code page.
  - **Rating rationale** — Common enough among users of finished programs, and the error message does not name the cause. Confidence is limited because the replacement of characters is known Windows behavior that was not tried here.
  - **Fix strategy** — Use the wide functions and open the files with a wide name, or document the limit.

- [x] **8.** `./libbacktrace/libbacktrace/foreign_program.test.c:274` — Medium · high · Test defect · test quality
  - **Symptom → cause** — Every address except the first of a function is accepted if its frame has no file or no function. The test takes it for a gap between two functions, but does not check that it is one.
  - **Safeguarded behavior** — The text of the test (`./libbacktrace/libbacktrace/foreign_program.test.c:620-624`) and `./libbacktrace/tests/data/foreign-program/README.md:103`: every address of every function is looked up, and each frame names a function and a line.
  - **Misleading case** — The library loses the last lines of a function or ends its range too early. The lookups fall back to the symbol without a file, line 275 skips them, and the test passes. Without debug information an empty name is accepted in the same way (`:322-325`), and line 0 is accepted with any file (`:214-215`).
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — Lost debug information inside functions goes unnoticed on all twelve targets.
  - **Rating rationale** — This is the only test of the readers for macOS and Windows with real compilers on Linux, and its claim is stronger than its check. The comparison with the expected files shows only the first address of each chain.
  - **Fix strategy** — Accept a gap only as one run that reaches the end of the function, and limit the frames with line 0.

- [x] **9.** `./libbacktrace/libbacktrace/elf/CMakeLists.txt:24` — Medium · high · Test defect · test quality
  - **Symptom → cause** — If zlib, zstd or liblzma is missing, the comparison with the original library is left out and the test still passes. The option that makes missing tools an error does not know these libraries.
  - **Safeguarded behavior** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:16-18` ("Neither may go unnoticed") and `./docs/testing.md:73-81`.
  - **Misleading case** — The CI job "Linux (i386 gcc)" sets `LIBBACKTRACE_REQUIRE_ALL_TESTS=ON`, but installs only the 64-bit libraries (`./.github/workflows/build.yml:184`, `:209`). The tests print "UNSUPPORTED" (`./libbacktrace/libbacktrace/elf/elf_zlib.test.c:509`, `elf_zstd.test.c:582`, `elf_lzma.test.c:598`) and pass.
  - **Linked finding** — none established; the 32-bit paths of the decoders are affected, compare finding 17
  - **Evidence status** — Confirmed by existing CI logs: job "Linux (i386 gcc)" of the run for commit `d2ce2e4`, whose tree is the same as the analyzed one, reports "not found" for all three libraries and passes 85 tests.
  - **Impact** — The three decoders are never tested with large data on a 32-bit target. In the job "Linux (gcc-13)", liblzma is missing as well.
  - **Rating rationale** — The job exists for 32-bit problems and claims to be complete.
  - **Fix strategy** — Add the libraries to the list of what is missing, and install those for i386.

- [x] **10.** `./libbacktrace/libbacktrace/elf/elf.c:4726` — Medium · high · Coverage gap · test quality
  - **Symptom → cause** — No test gives a damaged compressed section to the reader.
  - **Risk path** — `elf_uncompress_chdr()`: section shorter than its header (`./libbacktrace/libbacktrace/elf/elf.c:4739`), failed decompression with cleanup (`:4758`, `:4767`, `:4782`), unknown kind of compression (`:4772`); a debug section out of range at `:6255`.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; text search for `SHF_COMPRESSED` and `zdebug`; an existing local coverage report.
  - **Result** — No test found within the searched scope. The tests of the decoders and the fuzz targets call the hooks `backtrace_uncompress_*`, which bypass this function; only valid compressed programs reach it.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — A mistake there would turn a damaged file into a crash or a double release without notice.
  - **Rating rationale** — Entry point for data of unknown quality; the code was read and no error was found.
  - **Fix strategy** — Craft ELF files with compressed sections and give them to the helpers for damage and failing allocations.

- [x] **11.** `./libbacktrace/libbacktrace/testing/object_file.c:285` — Medium · high · Coverage gap · test quality
  - **Symptom → cause** — Damage and failing allocations are tried only with plain files, not with those that lead to a second file or a nested one.
  - **Risk path** — Separate debug files (`./libbacktrace/libbacktrace/elf/elf.c:804-1070`), `.gnu_debugdata` (`:6528-6552`), universal files and dSYM (`./libbacktrace/libbacktrace/macho/macho.c:698-889`), archives and loaded modules of AIX (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1459-1584`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; calls of `object_file_damage()` and `object_file_fail_allocations()`: `elf.test.c:909-922`, `macho.test.c:186-189`, `pecoff.test.c:192-195`, `xcoff.test.c:582-583`.
  - **Result** — No test found within the searched scope that damages these files at every byte or lets each allocation fail while they are read. Single changed fields are covered.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Findings 19, 20 and 16 are in such paths and were not noticed.
  - **Rating rationale** — The helpers are the strongest protection of the readers; these paths have the most complicated ownership.
  - **Fix strategy** — Let the helpers take a set of files instead of one.

### 🟢 Low

- [x] **12.** `./libbacktrace/libbacktrace/elf/elf.c:6604` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The sum of the sizes of the debug sections is signed and can overflow; so can the addition of 0x10000. The range check looks at each section alone.
  - **Violated contract or invariant** — C17 6.5p5; damaged files may give wrong names, but must not lead to a crash: `./docs/testing.md:112` and `:143-144`, and the range check in `./libbacktrace/libbacktrace/private/internal.h:322-330`, which exists because the readers calculate with both values.
  - **Feasible path** — First lookup → `elf_add()` → sum (`./libbacktrace/libbacktrace/elf/elf.c:6580`, `:6590`) → comparison (`:6604`), before anything compares with the size of the file.
  - **Trigger and premises** — A damaged ELF64 file with one debug section at 0x40 with size 0x7fffffffffffff00.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Undefined behavior; an abort with UndefinedBehaviorSanitizer, otherwise the later error "file too short".
  - **Rating rationale** — Certain, but without a visible effect in normal builds.
  - **Fix strategy** — Add unsigned with a limit, or compare without adding.

- [x] **13.** `./libbacktrace/libbacktrace/elf/elf.c:6858` — Low · medium · Runtime defect · resources
  - **Symptom → cause** — On systems that name the program in the list of modules, a program that is not position-independent is read twice.
  - **Violated contract or invariant** — The comment at `./libbacktrace/libbacktrace/elf/elf.c:6843-6846`: "so don't open it again by that name".
  - **Feasible path** — `backtrace_initialize()` reads the program (`:6905`) and leaves no open descriptor (`:6921`) → the first entry of `dl_iterate_phdr()` is the program → it is opened by its name (`:6858`) and read again (`:6866`).
  - **Trigger and premises** — A program built with `-no-pie` on musl; probably also on FreeBSD. glibc gives an empty name, which `:6853` skips.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Twice the time and memory, and each error twice. After a change of the directory, a relative name can lead to another ELF file, whose names are then added.
  - **Rating rationale** — Limited cost. The behavior of musl is known from its source, but was not checked for this case.
  - **Fix strategy** — Recognize the first entry as the program in both cases.

- [x] **14.** `./libbacktrace/libbacktrace/elf/elf.c:6459` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — A separate debug file counts as used even if it has no DWARF. The lines in the program itself are then ignored.
  - **Violated contract or invariant** — The comment at `./libbacktrace/libbacktrace/elf/elf.c:6451-6452`: "If it cannot be used, go on with what this file has."
  - **Feasible path** — `elf_add()` for the debug file returns 1 without debug sections (`:6593-6597`) → `has_debugfile` is set (`:6459`, `:6476`) → return before the program's own sections (`:6489-6502`).
  - **Trigger and premises** — A program with its own DWARF, and a file with the same build ID or a matching link that contains only symbols.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Names without files and lines although the program has them.
  - **Rating rationale** — An unusual combination.
  - **Fix strategy** — Decide by whether the file has supplied debug information.

- [x] **15.** `./libbacktrace/libbacktrace/elf/elf.c:6269` — Low · medium · Runtime defect · correctness
  - **Symptom → cause** — The build ID of a common debug file (`.gnu_debugaltlink`) is compared only if the file has one. A file without a build ID is accepted.
  - **Violated contract or invariant** — The test at `./libbacktrace/libbacktrace/elf/elf.test.c:670-671` states the rule: the file must have the build ID that the section names.
  - **Feasible path** — `elf_add()` → file opened by its name without a checksum (`./libbacktrace/libbacktrace/elf/elf.c:6508-6515`) → the comparison (`:6290-6298`) is inside the branch for the section `.note.gnu.build-id`.
  - **Trigger and premises** — A file with the expected name, DWARF and no build ID. `dwz` always writes one, so it must come from elsewhere.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Function names from an unrelated file.
  - **Rating rationale** — Clear gap in the check, but an unlikely file.
  - **Fix strategy** — After the loop over the sections, refuse the file if an ID was asked for and none was found.

- [x] **16.** `./libbacktrace/libbacktrace/elf/elf.c:6770` — Low · high · Runtime defect · resources
  - **Symptom → cause** — If a later step fails, sections that were already decompressed and the work table are not released.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/private/internal.h:180-181`; the memory does not belong to the state, because nothing was stored that refers to it.
  - **Feasible path** — `elf_add()` decompresses (`./libbacktrace/libbacktrace/elf/elf.c:6691`, `:6732`) → a later section or `backtrace_dwarf_add()` fails (`:6759-6764`) → the cleanup releases only views.
  - **Trigger and premises** — A module with compressed debug sections and one unit with an unknown DWARF version, or too little memory for the second section.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The decompressed debug information of the module is lost once for each state, possibly hundreds of megabytes.
  - **Rating rationale** — Rare, and only once.
  - **Fix strategy** — Remember which sections were allocated and release them in the common cleanup.

- [x] **17.** `./libbacktrace/libbacktrace/elf/elf.c:5866` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — With a 32-bit `size_t`, the size of the XZ index can wrap so that the check accepts it. One or two bytes behind the data are read.
  - **Violated contract or invariant** — As in finding 1. The XZ format requires the index to lie inside the stream.
  - **Feasible path** — `elf_add()` → `.gnu_debugdata` → `elf_uncompress_lzma()` → calculation (`./libbacktrace/libbacktrace/elf/elf.c:5853`) → check (`:5866`) → reads at `:5876` and `:5884`.
  - **Trigger and premises** — ILP32, stored size 0x3ffffffc and a matching checksum of the footer. The size becomes 0xfffffff4, the sum with 12 becomes 0.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Read behind the buffer; usually without a visible effect.
  - **Rating rationale** — The checksum makes random damage improbable.
  - **Fix strategy** — Compare the stored value with the remaining size before multiplying.

- [x] **18.** `./libbacktrace/libbacktrace/elf/elf.c:5889` — Low · medium · Runtime defect · correctness
  - **Symptom → cause** — `.gnu_debugdata` with more than one XZ block is dropped without a message.
  - **Violated contract or invariant** — The XZ format allows any number of blocks. The comment at `./libbacktrace/libbacktrace/elf/elf.c:5229` justifies the restrictions with the defaults of the program `xz`; since version 5.6.0 it uses several threads by default and then splits large input (from its release notes as remembered, not looked up).
  - **Feasible path** — `elf_add()` (`./libbacktrace/libbacktrace/elf/elf.c:6528`) → `elf_uncompress_lzma()` returns 0 at `:5889` → no symbols, no error.
  - **Trigger and premises** — A symbol table for `.gnu_debugdata` larger than one block, 24 MiB with the default preset, compressed with a new `xz`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Functions that only this table names have no name.
  - **Rating rationale** — Concerns only very large programs; the version statement was not verified.
  - **Fix strategy** — Read all entries of the index and decode the blocks one after the other, or document the limit.

- [x] **19.** `./libbacktrace/libbacktrace/macho/macho.c:733` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The size of the table of architectures is multiplied in 32 bits on ILP32 and can wrap; the loop still uses the full number.
  - **Violated contract or invariant** — As in finding 1. A similar place in the same file converts first (`./libbacktrace/libbacktrace/macho/macho.c:477`).
  - **Feasible path** — First lookup → `macho_add()` (`./libbacktrace/libbacktrace/macho/macho.c:982`, `:1001`) → `macho_add_fat()` → view (`:733`) → loop (`:739`).
  - **Trigger and premises** — A 32-bit build of the reader and 0x0CCCCCCD architectures of 20 bytes: the view has 4 bytes.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Reads behind the view, probably a crash.
  - **Rating rationale** — Damaged file and 32-bit builds of this reader only, which in practice are test builds.
  - **Fix strategy** — Multiply in 64 bits.

- [x] **20.** `./libbacktrace/libbacktrace/macho/macho.c:1125` — Low · high · Runtime defect · resources
  - **Symptom → cause** — The views of the debug sections stay mapped if a dSYM file is refused or its DWARF cannot be used.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/private/internal.h:156`: a view is released with `backtrace_release_view()`; nothing refers to these.
  - **Feasible path** — `macho_add_dsym()` → `macho_add()` maps the sections (`./libbacktrace/libbacktrace/macho/macho.c:313`) → the UUID differs (`:1124`) → return without release; the same at `:1140` and `:1152`.
  - **Trigger and premises** — A dSYM of an older build beside a program that was built again.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Up to nine views for each module, once for each state.
  - **Rating rationale** — An everyday situation during development, small and limited cost.
  - **Fix strategy** — Release the collected views on both ways out.

- [x] **21.** `./libbacktrace/libbacktrace/mmapio.c:67` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The check that a size fits `size_t` comes before the rounding to whole pages. The rounded size can wrap, and a much smaller view counts as success.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/private/internal.h:149-150`: a view of the requested size or an error.
  - **Feasible path** — `elf_get_view()` for the section names (`./libbacktrace/libbacktrace/elf/elf.c:6197`) → `backtrace_get_view()` checks (`./libbacktrace/libbacktrace/mmapio.c:41`) and rounds (`:66-67`) → read at the end of the names (`./libbacktrace/libbacktrace/elf/elf.c:6203`).
  - **Trigger and premises** — ILP32 with a 64-bit `off_t`, a file of 4 GiB or more, and a section of 0xFFFFFFFF bytes at 0x40.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Read outside the view, probably a crash.
  - **Rating rationale** — Several unusual conditions at once.
  - **Fix strategy** — Check the rounded size.

- [x] **22.** `./libbacktrace/libbacktrace/dwarf.c:3449` — Low · high · Runtime defect · numerics
  - **Symptom → cause** — For line tables with several operations per instruction, the address is multiplied before the division; the standard divides first.
  - **Violated contract or invariant** — DWARF 4 and 5, section 6.2.5.1: the advance is `minimum_instruction_length * ((op_index + operation advance) / maximum_operations_per_instruction)`.
  - **Feasible path** — Lookup → `read_line_info()` → `read_line_program()` at `./libbacktrace/libbacktrace/dwarf.c:3449`, `:3511` and `:3544`.
  - **Trigger and premises** — More than one operation per instruction, as for VLIW processors. With a length of 16, three operations and an advance of 1: 5 instead of 0.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong lines after the first such row. With one operation the result is exact, and all supported targets use one.
  - **Rating rationale** — A clear difference from the standard without a supported target that meets it.
  - **Fix strategy** — Divide first, in one function for the three places.

- [x] **23.** `./libbacktrace/libbacktrace/dwarf.c:4515` — Low · high · Runtime defect · concurrency
  - **Symptom → cause** — A thread that runs out of memory can replace the data that another thread has read for the same unit with the mark "unusable".
  - **Violated contract or invariant** — The comment at `./libbacktrace/libbacktrace/dwarf.c:4509-4511`: it does not matter which result remains, because both are the same.
  - **Feasible path** — Two threads in `dwarf_lookup_pc()` find no data (`./libbacktrace/libbacktrace/dwarf.c:4503`) → one stores its result → an allocation of the other fails (`:4346-4356`) → it stores the mark (`:4515`).
  - **Trigger and premises** — Flag THREADED, simultaneous first lookups in one unit, and a failing allocation in only one of them.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — This unit gives names without files and lines until the program ends.
  - **Rating rationale** — Rare combination, no crash.
  - **Fix strategy** — Store the mark only if nothing has been stored yet.

- [x] **24.** `./libbacktrace/libbacktrace/dwarf.c:1446` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — `bsearch()` gets a null pointer if the common debug file has no units.
  - **Violated contract or invariant** — C17 7.22.5p1; the file states the rule itself (`./libbacktrace/libbacktrace/dwarf.c:2130-2131`) and follows it elsewhere.
  - **Feasible path** — `read_referenced_name_from_attr()` → `find_unit()` with the units of the common file (`./libbacktrace/libbacktrace/dwarf.c:3716`).
  - **Trigger and premises** — A common file with the right build ID, with strings but without units, and a reference into it.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Formally undefined; in practice the name is missing. UndefinedBehaviorSanitizer can report it.
  - **Rating rationale** — No practical effect known.
  - **Fix strategy** — Return early for zero units.

- [x] **25.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:818` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The first line of a function is decreased as a signed number before the conversion to unsigned.
  - **Violated contract or invariant** — C17 6.5p5; damaged files may give wrong names, but must not lead to a crash: `./docs/testing.md:112` and `:143-144`, and the range check in `./libbacktrace/libbacktrace/private/internal.h:322-330`, which exists because the readers calculate with both values.
  - **Feasible path** — Lookup → `xcoff_fileline()` → `xcoff_lookup_pc()` at `./libbacktrace/libbacktrace/xcoff/xcoff.c:814` or `:818`; the value comes unchecked from the file (`:1015-1017`, `:1032`).
  - **Trigger and premises** — First line 0x80000000 in a damaged file.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Signed overflow; an abort with a sanitizer, otherwise a wrong line.
  - **Rating rationale** — One value in a damaged file. The test of damage never produces it.
  - **Fix strategy** — Convert first, then subtract.

- [x] **26.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:755` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — If no line entry belongs to an address, the calculation still goes on with 0 and gives the line before the function, or -1.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:123-124`: 0 if the line is not available.
  - **Feasible path** — Lookup → loop ends without a match (`./libbacktrace/libbacktrace/xcoff/xcoff.c:783`, `:788`) → addition (`:818`) → callback (`:828`).
  - **Trigger and premises** — An address before the first line entry of its function: with first line 10 the result is 9; with first line 0 it is -1.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A wrong line that looks plausible.
  - **Rating rationale** — Whether compilers for AIX write such functions is not known; the calculation itself is certain.
  - **Fix strategy** — Report the first line of the function, or 0, if no entry matches.

- [x] **27.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:1335` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — The offset of an archive member is added to the offset of a section as a signed number; the range check does not include it.
  - **Violated contract or invariant** — C17 6.5p5; damaged files may give wrong names, but must not lead to a crash: `./docs/testing.md:112` and `:143-144`, and the range check in `./libbacktrace/libbacktrace/private/internal.h:322-330`, which exists because the readers calculate with both values.
  - **Feasible path** — First lookup on AIX → `xcoff_armem_add()` (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1606`) → `xcoff_add()` → check without the member (`:1300`) → addition (`:1335`).
  - **Trigger and premises** — A damaged member at 0x200 with a debug section at 0x7ffffffffffffff0.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Signed overflow; without a sanitizer an error when reading.
  - **Rating rationale** — Damaged files only.
  - **Fix strategy** — Include the offset of the member in the check.

- [x] **28.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:831` — Low · high · Runtime defect · resources
  - **Symptom → cause** — The string table stays in memory if the file has one but no symbols.
  - **Violated contract or invariant** — The comment at `./libbacktrace/libbacktrace/pecoff/pecoff.c:826-827` justifies keeping it with the names that point into it; here there are none.
  - **Feasible path** — `coff_add()` reads the table (`:743`) → no symbols (`:798`) → both successful ways out release only the other views (`:831-836`, `:858-860`, `:902`).
  - **Trigger and premises** — A DLL with long section names but without symbols.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The size of the table is lost for each module, and again each time such a DLL is loaded with the flag THREADED.
  - **Rating rationale** — Small amounts.
  - **Fix strategy** — Release it after the comparison of the section names if no symbol was stored.

- [x] **29.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1051` — Low · high · Runtime defect · performance
  - **Symptom → cause** — The program is recognized in the list of modules by comparing the text of two paths. With another spelling it is read twice.
  - **Violated contract or invariant** — The purpose of the comparison is to skip the file that `:1029` has already read.
  - **Feasible path** — `backtrace_create_state(argv[0], …)` → `coff_add()` for the program (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1029`) → `strcmp()` with the full path fails (`:1051`) → `coff_add()` again (`:1065`).
  - **Trigger and premises** — Windows, and a relative name or another spelling of the path.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Twice the time and memory for the program at the first lookup; the results are the same.
  - **Rating rationale** — Easy to trigger, small effect.
  - **Fix strategy** — Compare the handles, which are known.

- [x] **30.** `./libbacktrace/libbacktrace/unknown/unknown.c:47` — Low · high · Runtime defect · resources
  - **Symptom → cause** — The reader for unknown formats never closes the file.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/private/internal.h:241-242`: the function closes the descriptor if it is not needed.
  - **Feasible path** — First lookup → `backtrace_open()` (`./libbacktrace/libbacktrace/fileline.c:332`) → `backtrace_initialize()` ignores the descriptor (`./libbacktrace/libbacktrace/unknown/unknown.c:47`); the caller does not close it either.
  - **Trigger and premises** — A library built with `LIBBACKTRACE_PLATFORM=unknown`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — One descriptor for each state, and one more for each thread that initializes at the same time.
  - **Rating rationale** — This configuration gives no backtraces anyway.
  - **Fix strategy** — Close the descriptor.

- [x] **31.** `./libbacktrace/libbacktrace/unknown/unknown.c:50` — Low · high · Runtime defect · concurrency
  - **Symptom → cause** — The same function writes a shared field without an atomic operation, also with the flag THREADED.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/private/internal.h:98-100`; C17 5.1.2.4p25.
  - **Feasible path** — Two threads make the first lookup → `backtrace_initialize()` → `./libbacktrace/libbacktrace/unknown/unknown.c:50`.
  - **Trigger and premises** — A library built with `LIBBACKTRACE_PLATFORM=unknown` and the flag THREADED.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Formally a data race; both write NULL.
  - **Rating rationale** — No practical effect.
  - **Fix strategy** — Leave the assignment out; the state starts with zeros.

- [x] **32.** `./libbacktrace/libbacktrace/posix.c:49` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — A file without read permission counts as missing. With `BACKTRACE_FLAG_FILE_ONLY` the caller gets ENOENT for a file that exists.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:41`: a value greater than 0 is an errno value. `./docs/usage.md:586` sends the user to this error for the cause.
  - **Feasible path** — First lookup → `backtrace_open()` sees EACCES and reports nothing (`./libbacktrace/libbacktrace/posix.c:49-50`) → `fileline_initialize()` reports ENOENT with the name (`./libbacktrace/libbacktrace/fileline.c:345`).
  - **Trigger and premises** — A state for one file that the user may not read.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — "No such file or directory" for an existing file.
  - **Rating rationale** — Treating both alike has a documented reason when other names follow, but not when the file is the only one.
  - **Fix strategy** — Keep the error of the attempt and report it if no other name succeeds.

- [x] **33.** `./libbacktrace/tools/run_alloc_test.sh:50` — Low · high · Test defect · test quality
  - **Symptom → cause** — The loop ends without an error if the count of allocations is not a plain number, and the script reports success.
  - **Safeguarded behavior** — The out-of-memory test: each chosen allocation fails in a run of its own (`./libbacktrace/cmake/libbacktrace-unit-tests.cmake:436-441`).
  - **Misleading case** — The program prints one more line, for example a message of the coverage runtime. The comparison in line 50 fails with status 2, the loop ends, and line 84 returns 0. A count of 0 passes as well.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — The test would do nothing without notice.
  - **Rating rationale** — No such run was found: local logs show 73,650 allocations with changes of the status, and on Windows the test runs for 8 seconds.
  - **Fix strategy** — Refuse a count that is not a positive number, and require at least one failing run.

- [x] **34.** `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:447` — Low · high · Test defect · test quality
  - **Symptom → cause** — Variants of tests disappear without a message if a check of the compiler or linker fails, or if `dwz` fails.
  - **Safeguarded behavior** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:16-18` and the option `LIBBACKTRACE_REQUIRE_ALL_TESTS`.
  - **Misleading case** — A linker without zstd drops the zstd variants (`:499-508`); the same holds for DWARF 5 (`:447`), LTO (`:485`), 64-bit DWARF (`:492`) and build IDs (`:533`). A failing `dwz` becomes a skipped test (`./libbacktrace/tools/process_test_binary.sh:48-53`).
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — A changed runner image can reduce the tests without notice.
  - **Rating rationale** — In the CI logs that were read, all these checks succeeded.
  - **Fix strategy** — Add failed checks to the list of what is missing.

- [x] **35.** `./libbacktrace/libbacktrace/object_testfiles.test.c:156` — Low · high · Test defect · test quality
  - **Symptom → cause** — The state is created without `BACKTRACE_FLAG_FILE_ONLY`. If an input file is missing, the library reads the test program instead.
  - **Safeguarded behavior** — The results for the files of other tools, here XCOFF.
  - **Misleading case** — In a clone without the directory `xcoff/`, the reader refuses the ELF test program with "executable file is not XCOFF", which is exactly the expected output for both XCOFF files.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — Two tests pass without their input.
  - **Rating rationale** — The configuration checks only one other directory (`./libbacktrace/cmake/libbacktrace-unit-tests.cmake:180`); CI uses a fixed commit.
  - **Fix strategy** — Set the flag.

- [x] **36.** `./libbacktrace/libbacktrace/error_callback.test.c:74` — Low · high · Test defect · test quality
  - **Symptom → cause** — On macOS, the lookups with NULL as error callback never meet an error.
  - **Safeguarded behavior** — The text of the test: NULL is allowed when an error occurs, also for an executable that is not an object file.
  - **Misleading case** — The Mach-O reader takes the images of dyld instead of the given file (`./libbacktrace/libbacktrace/macho/macho.c:1238-1243`). The functions return 0 with and without an error.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — A crash with NULL on this path would be missed on macOS.
  - **Rating rationale** — Linux and Windows do reach the error.
  - **Fix strategy** — Set the flag FILE_ONLY and confirm with a real callback that there is an error.

- [x] **37.** `./libbacktrace/libbacktrace/testing/object_file.c:285` — Low · high · Test defect · test quality
  - **Symptom → cause** — The helper for failing allocations asks only whether some error was reported, and does not check that the undisturbed lookup has none or that anything was allocated.
  - **Safeguarded behavior** — A failing allocation is reported (the text of the check at `./libbacktrace/libbacktrace/testing/object_file.c:314`).
  - **Misleading case** — For files with only debug information, every symbol lookup reports "no symbol table" anyway, so half of these checks cannot fail (`elf.test.c:910`, `macho.test.c:187`, `pecoff.test.c:193`, `xcoff.test.c:582`). With a count of 0 the helper passes too.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — A swallowed failure would be missed there.
  - **Rating rationale** — The other half, and files with symbols, are checked effectively. `dwarf_forms.test.c:609-610` already does it right.
  - **Fix strategy** — Require an undisturbed lookup without errors and a count above 0.

- [x] **38.** `./libbacktrace/libbacktrace/elf/elf_zlib.test.c:279` — Low · high · Test defect · test quality
  - **Symptom → cause** — The sample "empty" cannot fail: after a failed decompression the function still returns 1 with size 0, which is the expected size.
  - **Safeguarded behavior** — Decompression of an empty stream.
  - **Misleading case** — A decoder that refuses every empty stream (`./libbacktrace/libbacktrace/elf/elf.c:4705-4709`) passes.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — Limited to this sample.
  - **Rating rationale** — The other samples have content.
  - **Fix strategy** — Check that a buffer was returned.

- [x] **39.** `./libbacktrace/libbacktrace/elf/elf.test.c:381` — Low · high · Test defect · test quality
  - **Symptom → cause** — Several negative checks also accept that the lookup gave nothing at all or something else that is wrong.
  - **Safeguarded behavior** — What the titles of the checks say.
  - **Misleading case** — `./libbacktrace/libbacktrace/elf/elf.test.c:381` (no file) and `:719` (not "inner") are true for a lookup without any frame; `:744-747` uses a file without DWARF, so the result is the same with and without the check of the name; `./libbacktrace/libbacktrace/xcoff/xcoff.test.c:566` as the first; `./libbacktrace/libbacktrace/dwarf_forms.test.c:211-216` says "has no name", but accepts any other wrong name.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — Lost results would pass at five places.
  - **Rating rationale** — Other tests check the same functions with exact results.
  - **Fix strategy** — Check the number of frames and the exact remaining result, as `xcoff.test.c:519-520` does.

- [x] **40.** `./libbacktrace/libbacktrace/elf/elf_zlib.test.c:444` — Low · high · Test defect · test quality
  - **Symptom → cause** — If a repeated decompression of the large sample fails, the test prints a message but does not count a failure.
  - **Safeguarded behavior** — Decompression of large data.
  - **Misleading case** — A decoder that fails from the second run on. The same in `elf_zstd.test.c:520-526` and `elf_lzma.test.c:523-530`.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — Errors that depend on repetition are lost.
  - **Rating rationale** — The first run is compared completely.
  - **Fix strategy** — Count the failure.

- [x] **41.** `./libbacktrace/libbacktrace/xcoff/xcoff.test.c:421` — Low · high · Test defect · test quality
  - **Symptom → cause** — The list of loaded modules is built in a buffer of 2048 bytes without a check; the names are full paths.
  - **Safeguarded behavior** — Loaded modules of AIX.
  - **Misleading case** — A long build path: three modules with some 600 characters each write behind the buffer, and the test fails with a correct library.
  - **Linked finding** — none established
  - **Evidence status** — Static reading of the test; not executed.
  - **Impact** — A misleading failure or a crash of the test.
  - **Rating rationale** — Unusual path lengths.
  - **Fix strategy** — Check the remaining size.

- [x] **42.** `./libbacktrace/libbacktrace/sort.c:111` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Nothing notices if the change from quicksort to heapsort is lost.
  - **Risk path** — The limit of the depth, which prevents quadratic time.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `depth`, `heap`.
  - **Result** — The test sorts slow input (`./libbacktrace/libbacktrace/sort.test.c:149-170`), but checks only the order. Whether the limit takes effect is unverified.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Large symbol tables could take minutes again, as `./libbacktrace/libbacktrace/sort.c:20-25` describes.
  - **Rating rationale** — The code was read and is right.
  - **Fix strategy** — Count the comparisons and check a limit.

- [x] **43.** `./libbacktrace/libbacktrace/backtrace.c:112` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — No test takes a backtrace through a signal handler.
  - **Risk path** — The address of the interrupted frame must not be decreased (`./libbacktrace/libbacktrace/backtrace.c:112`, `./libbacktrace/libbacktrace/simple.c:56`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `sigaction`, `signal(`, `raise(`: no call found.
  - **Result** — No test found within the searched scope, although `./docs/usage.md:233-345` recommends exactly this use.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — The crashing line could be reported wrongly without notice.
  - **Rating rationale** — Main use of the library; the code is short and right.
  - **Fix strategy** — Add a test that raises a signal and checks the line of the interrupted frame.

- [x] **44.** `./libbacktrace/libbacktrace/simple.c:82` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — The exact number of skipped frames is not checked for `backtrace_simple()`.
  - **Risk path** — The conversion of the argument `skip`.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; calls of `backtrace_simple(`.
  - **Result** — Only "some frames" or "none" is checked for skip above 0 (`./libbacktrace/libbacktrace/skip.test.c:47-54`). For `backtrace_full()` exact checks exist (`./libbacktrace/libbacktrace/backtrace.test.c:438-442`).
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — A shift by one frame would pass.
  - **Rating rationale** — One line of code.
  - **Fix strategy** — Compare the addresses with those of skip 0.

- [x] **45.** `./libbacktrace/libbacktrace/fileline.c:239` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Which result remains when several threads initialize with different success is not tested.
  - **Risk path** — `backtrace_publish()` (`./libbacktrace/libbacktrace/fileline.c:239`) and the second look at the DWARF data (`:494-496`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `backtrace_publish`, `fileline_data`: no hit in tests.
  - **Result** — No test found within the searched scope. In `threads.test.c` all threads read the same files and get the same function.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Lost line numbers after a race would not be noticed.
  - **Rating rationale** — Read and found right; errors of this kind were fixed here before.
  - **Fix strategy** — Call the function directly with each combination.

- [x] **46.** `./libbacktrace/libbacktrace/dwarf.c:2524` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — The limits for nested entries and chains of references have no test with a checked result.
  - **Risk path** — `DWARF_MAX_DEPTH` (`./libbacktrace/libbacktrace/dwarf.c:2524`, `:3922`) and `DWARF_MAX_REFERENCES` (`:732`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `nested`, `depth`, `1024`, `too many`, `origin`.
  - **Result** — No test found within the searched scope. Inputs of the fuzz corpus reach some of it, but nothing checks the outcome or the use of the stack.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Finding 4 was not noticed.
  - **Rating rationale** — Protection against damaged data only.
  - **Fix strategy** — Craft both cases and run them in a thread with a small stack.

- [x] **47.** `./libbacktrace/libbacktrace/elf/elf.c:4275` — Low · medium · Coverage gap · test quality
  - **Symptom → cause** — Two valid forms of zstd data are never decoded in a test.
  - **Risk path** — More than 0x7eff sequences (`./libbacktrace/libbacktrace/elf/elf.c:4270-4276`) and a repeated offset decreased by one (`:4463-4468`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; an existing local coverage report, in which both are not executed.
  - **Result** — No test found within the searched scope that checks them.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — An error would damage valid debug information.
  - **Rating rationale** — Both were read and agree with the format. Confidence is limited because the report does not say which optional tests ran.
  - **Fix strategy** — Add frames that use both forms.

- [x] **48.** `./libbacktrace/libbacktrace/dwarf.c:3549` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Parts of the line number program are not checked.
  - **Risk path** — More than one operation per instruction (`./libbacktrace/libbacktrace/dwarf.c:3449`, `:3511`, `:3544`) and the operand of `DW_LNS_fixed_advance_pc` (`:3549`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `fixed_advance`, header fields in `testing/dwarf_unit.c`.
  - **Result** — The generated line tables always have the value 1 for both header fields (`./libbacktrace/libbacktrace/testing/dwarf_unit.c:474-476`) and the operand 0.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Finding 22 was not noticed.
  - **Rating rationale** — The usual forms are covered well.
  - **Fix strategy** — Make both fields options of the generator.

- [x] **49.** `./libbacktrace/libbacktrace/dwarf.c:1320` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — The common debug file is never damaged or fuzzed.
  - **Risk path** — References and strings in the other file (`./libbacktrace/libbacktrace/dwarf.c:1303-1328`, `:3715-3726`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `alternate`, `altlink` in tests and fuzz targets.
  - **Result** — The fuzz target and the damage test pass no second file (`./libbacktrace/libbacktrace/dwarf.fuzz.c:69-71`, `./libbacktrace/libbacktrace/dwarf_forms.test.c:540-541`). Valid data and one missing reference are covered.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Out-of-range references would not be noticed.
  - **Rating rationale** — The range checks were read and are right.
  - **Fix strategy** — Split the input of the fuzz target into two files.

- [x] **50.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:1214` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Several forms of XCOFF files have no sample.
  - **Risk path** — Overflow of the number of lines in 32-bit files (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1213-1224`), lines relative to an include file (`:814`), long file names (`:969-972`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `STYP_OVRFLO`, `0x8000`.
  - **Result** — No test found within the searched scope.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Large programs for AIX could lose their lines without notice.
  - **Rating rationale** — AIX itself is not available for tests; crafted files are.
  - **Fix strategy** — Craft one file for each form.

- [x] **51.** `./libbacktrace/libbacktrace/elf/elf.c:6611` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Reading the debug sections one by one is not checked.
  - **Risk path** — Sections more than 512 MiB apart (`./libbacktrace/libbacktrace/elf/elf.c:6611-6639`, `:6695`, `:6738`).
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; `0x20000000`, `split`.
  - **Result** — No test found within the searched scope; crafted files have at most 8192 bytes (`./libbacktrace/libbacktrace/testing/object_file.h:19`).
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Very large programs could lose their debug information without notice.
  - **Rating rationale** — The branch was read and is right.
  - **Fix strategy** — Use a sparse file.

- [x] **52.** `./.github/workflows/build.yml:335` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — The sanitizers never see the tests with `dwz` or MinGW.
  - **Risk path** — The common debug file and the programs of MinGW under AddressSanitizer.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` below `./libbacktrace/libbacktrace/`, `testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/` and the CMake files of the package, read in full; CI logs.
  - **Result** — The jobs "Preset asan" and "Linux (gcc-13)" report: missing dwz, mingw_gcc, mingw_nm, mingw_strip. The jobs that have these tools run without sanitizers.
  - **Evidence status** — Confirmed by existing CI logs of the run for commit `d2ce2e4`, whose tree is the same.
  - **Impact** — Invalid memory access in these paths can pass unnoticed.
  - **Rating rationale** — Crafted files cover part of it.
  - **Fix strategy** — Install the tools in the job for the sanitizers.

- [x] **53.** `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:303` — Low · high · Maintainability risk · maintainability
  - **Symptom → cause** — The programs for other systems are not built again after an update of the compiler.
  - **Locations** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:299-306`.
  - **Mechanism** — The dependencies name the script and the sources, but not the tools, whose paths stay the same.
  - **Evidence status** — Static comparison of the locations.
  - **Impact** — A local build tree goes on testing old programs; the advice in `./docs/testing.md:431` for failures after a compiler update does not help there. CI builds from scratch.
  - **Rating rationale** — Local builds only.
  - **Fix strategy** — Add the tools to the dependencies.

- [x] **54.** `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:173` — Low · high · Maintainability risk · maintainability
  - **Symptom → cause** — A comment and a restriction describe the time before `BACKTRACE_FLAG_FILE_ONLY`.
  - **Locations** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:173-179`.
  - **Mechanism** — The text says that the readers on Windows and macOS take the loaded modules and not the given file, and the configuration refuses these systems for that reason. With the flag this is no longer true.
  - **Evidence status** — Static comparison of the locations.
  - **Impact** — Tests that would be possible stay off, and the reason misleads.
  - **Rating rationale** — No wrong result. Best corrected together with the flag in `object_testfiles.test.c`.
  - **Fix strategy** — Set the flag in the test, and correct the comment and the restriction.

- [x] **55.** `./libbacktrace/cmake/libbacktrace-test-functions.cmake:104` — Low · high · Maintainability risk · maintainability
  - **Symptom → cause** — No test has a time limit.
  - **Locations** — `./libbacktrace/cmake/libbacktrace-test-functions.cmake:104`, `:127` and `:140`; the presets set none.
  - **Mechanism** — "It ends" is a criterion of the tests with damaged files. The default of CTest, 1500 seconds, is longer than the limit of most CI jobs, 20 minutes. `./docs/testing.md:434` recommends `--timeout` only by hand.
  - **Evidence status** — Static comparison of the locations.
  - **Impact** — An endless loop would appear as a cancelled job without the name of the test.
  - **Rating rationale** — Costs time only when it happens.
  - **Fix strategy** — Set a limit for all tests.

### ❔ Open questions

- [x] **56.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1083` — High · Open question · callbacks & async I/O
  - **Missing premise** — Whether the known crash of a plugin with its own copy of the library is an accepted limit. The registration for new DLLs cannot be undone and is meant only for the executable (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1080-1082`), but the check looks at the file name and not at where the code is. With NULL as file name and the flag THREADED, a DLL registers its own function as well.
  - **Missing evidence** — A decision of the project. `./docs/upstream/upstream-fixes.md:252-254` describes this as a remaining limitation with a workaround; `./docs/usage.md:501-514`, the text for users, does not.
  - **Potential impact if confirmed** — After the DLL is unloaded, the next load or unload of any DLL calls code that no longer exists, and the program crashes. A check of the module that contains the function would prevent it.

- [x] **57.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:932` — Medium · Open question · callbacks & async I/O
  - **Missing premise** — Whether it is safe to read a file inside the notification of the Windows loader. [Microsoft's description](https://learn.microsoft.com/en-us/windows/win32/devnotes/ldrdllnotification) says that it is unsafe to call functions of any other module there.
  - **Missing evidence** — A concrete pair of locks, or a load test with several threads that load DLLs. The existing test covers one simple case.
  - **Potential impact if confirmed** — A deadlock when DLLs are loaded after the first lookup of a state with the flag THREADED.

- [x] **58.** `./libbacktrace/libbacktrace/macho/macho.c:773` — Medium · Open question · correctness
  - **Missing premise** — Whether two parts for the same kind of processor in a universal file have to be told apart, such as arm64 and arm64e. The first one is always read; the comment states it, but not the consequence.
  - **Missing evidence** — A project decision, and a check of how common such files are among the programs of users. A dSYM file with both parts is refused if the first one does not match.
  - **Potential impact if confirmed** — Wrong names and lines for a program that runs from the second part.

- [x] **59.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:1164` — Low · Open question · correctness
  - **Missing premise** — What `BACKTRACE_FLAG_FILE_ONLY` promises for XCOFF. Shared objects are refused, and the address of the text is that of a normal program (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1207`), also if the file has another one.
  - **Missing evidence** — A decision whether `./libbacktrace/libbacktrace/backtrace.h:75-83` ("the addresses are those in the file") holds without exception; the tests expect the refusal.
  - **Potential impact if confirmed** — Shared objects cannot be examined, and programs linked to another address give names at shifted addresses.

- [x] **60.** `./libbacktrace/libbacktrace/elf/elf.c:4081` — Low · Open question · correctness
  - **Missing premise** — Whether debug sections with skippable zstd frames occur. RFC 8878 allows them; the decoder treats them as damage.
  - **Missing evidence** — A linker or tool that writes them; GNU ld and LLD are not known to.
  - **Potential impact if confirmed** — No files and lines for such a module.
  - **Decision** — Not supported until a linker writes such frames; noted in the code.

- [x] **61.** `./libbacktrace/libbacktrace/mmapio.c:69` — Low · Open question · robustness
  - **Missing premise** — Whether a valid file has a table of size 0 at an offset that is a multiple of the page size. `mmap()` refuses the length 0.
  - **Missing evidence** — A linker that writes a Mach-O file with `LC_SYMTAB` for zero symbols at offset 0.
  - **Potential impact if confirmed** — The whole module would be refused, including its debug information (`./libbacktrace/libbacktrace/macho/macho.c:477-486`).

## 6. Systemic patterns

1. **Sizes and offsets from files are calculated in a type that is too narrow or signed**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/elf.c:6576`, `./libbacktrace/libbacktrace/macho/macho.c:733`, `./libbacktrace/libbacktrace/mmapio.c:67`, `./libbacktrace/libbacktrace/xcoff/xcoff.c:1335`
   - **Approximate count and method** — 7 verified cases, counted by finding; the sums of offsets and sizes in the four readers were read. The shared check `backtrace_is_file_range()` covers one section, but neither `size_t` nor sums
   - **Searched scope** — production code as listed in section 4
   - **Linked findings** — 1, 12, 17, 19, 21, 25, 27

2. **A failure of one part, or an incomplete result, is applied to the whole**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/elf.c:6908`, `./libbacktrace/libbacktrace/elf/elf.c:6459`, `./libbacktrace/libbacktrace/dwarf.c:4515`
   - **Approximate count and method** — 3 verified cases, counted by finding
   - **Searched scope** — production code as listed in section 4
   - **Linked findings** — 3, 14, 23

3. **Early ways out forget memory, views or descriptors that belong to nobody yet**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/elf.c:6770`, `./libbacktrace/libbacktrace/macho/macho.c:1125`, `./libbacktrace/libbacktrace/pecoff/pecoff.c:831`, `./libbacktrace/libbacktrace/unknown/unknown.c:47`
   - **Approximate count and method** — 4 verified cases, counted by finding; the ways out of all readers were read
   - **Searched scope** — production code as listed in section 4
   - **Linked findings** — 16, 20, 28, 30

4. **Files are recognized by the text of their name**
   - **Representative locations** — `./libbacktrace/libbacktrace/pecoff/pecoff.c:1051`, `./libbacktrace/libbacktrace/elf/elf.c:6858`, `./libbacktrace/libbacktrace/fileline.c:194`
   - **Approximate count and method** — 3 verified cases and question 56, counted by finding
   - **Searched scope** — production code as listed in section 4
   - **Linked findings** — 29, 13, 7, 56

5. **Tests pass when nothing happened: missing tools, missing input or an empty result**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/CMakeLists.txt:24`, `./libbacktrace/libbacktrace/foreign_program.test.c:274`, `./libbacktrace/tools/run_alloc_test.sh:50`, `./libbacktrace/libbacktrace/testing/object_file.c:285`
   - **Approximate count and method** — 9 verified cases, counted by finding: all test defects except the ones for repeated decompression and the fixed buffer
   - **Searched scope** — test code as listed in section 4
   - **Linked findings** — 8, 9, 33, 34, 35, 36, 37, 38, 39
