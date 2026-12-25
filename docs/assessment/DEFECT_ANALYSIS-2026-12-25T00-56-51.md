# Code & Defect Analysis — libbacktrace

1. Identification of the codebase
   - **Repository** `https://github.com/dirkjink/libbacktrace.git`
   - **Commit (full object ID, SHA-1)** `b5d982a4a8fd3485af52e0d8020d48411ccf3ac2`
   - **Reference** `refs/heads/master`, no tag
   - **Working tree** Clean before report creation: no staged, unstaged, deleted, renamed, untracked or ignored files. No submodules
2. Scope of the analysis
   - **Scope root and targets** `./libbacktrace/`, library target `libbacktrace` (static and shared), its unit tests, fuzz targets and package test
   - **Included** All C sources, headers, test code, CMake files and test scripts of the package; `./docs/usage.md` and the CI definitions as evidence for contracts and configurations
   - **Excluded** Contents of the fuzz corpus `./libbacktrace/fuzz/corpus/`, generated API documentation, the documentation, release and scanning workflows, security and exploitability assessment
   - **Test-scope variant** (a) — tests included. Assumption: the request named the whole project and excluded nothing
3. Analysis environment & tools
   - **Target environment** Hosted C17 (`c_std_17`, compiler extensions off, `_GNU_SOURCE`; `_DARWIN_C_SOURCE` on Apple). Supported object formats ELF, Mach-O, PE/COFF and XCOFF. LP64, LLP64 and ILP32, little and big endian
   - **Build system** CMake with presets and Ninja; vcpkg toolchain in the presets. Local host, not used for a build: GCC 13.3.0, CMake 4.5.1, Ninja 1.11.1, GNU ld 2.42, glibc 2.39, x86_64 Linux
   - **Analyzed build** All configurations by source, no single binary. Main reference: preset `ci` (Release, static, `NDEBUG`), plus `dev`, `shared`, `multi`, `asan` and the source selection for `mmap.c`/`mmapio.c` and `alloc.c`/`read.c`
   - **Configuration evidence** `./libbacktrace/CMakeLists.txt`, `./CMakePresets.policy.json`, `./libbacktrace/cmake/`, `./.github/workflows/build.yml`. No `compile_commands.json` present
   - **Analysis tools used** Manual source review, text search, Git, inspection of existing CI results. Warning flags configured in the project: `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Wvla`
4. Placement & output
   - **Working directory (workdir)** `/home/dirk/IdeaProjects/libbacktrace`
   - **Report output path** `./docs/assessment/DEFECT_ANALYSIS-2026-12-25T00-56-51.md` (CET, UTC+01:00)
   - **Scope root relative to the workdir** `./libbacktrace/`
   - **Finding locations** relative to the workdir, such as `./libbacktrace/libbacktrace/print.c:58`

## 1. Executive summary

The library is carefully written, and its usual path, an ELF program with DWARF and one thread, showed no defect rated High in this review. The analysis found 75 confirmed items, 54 of them runtime defects, and 5 open questions; none is rated Critical. Four findings are rated High. `backtrace_print()` with the new MOREDATA flag always uses the wrong struct (finding 1). On Windows, addresses outside the executable get the name of its last function (finding 2). On Windows and AIX, symbol names can be used after they were freed (finding 3), and on AIX two different structs share one list (finding 4). The recurring causes are results that are published too early, shared fields changed in several steps, and four readers whose copies of the same logic have drifted apart. One damaged LZMA input makes the first lookup hang (finding 14). Everything in this report is a static argument: nothing was built, run or reproduced. AIX is not built in CI, so statements about it have the least support.

**Test verdict (variant a)**

- **How reliably would the suite detect concrete regressions?** Well for file, line and function names on Linux, and for the usual forms of DWARF and compressed data: these tests compare exact values, and their assertions stay active in Release builds. Poorly for errors that depend on the configuration: races, loaded modules on Windows, AIX, and memory errors after a failed allocation (findings 18, 22, 23).
- **How well do unit, integration and system tests cover the score-4/5 files?** Unit tests with generated files cover all four readers and the decoders. Integration tests with real programs are strong for ELF and thin for macOS and Windows. The only test of the public package makes one call path (finding 19). This distribution means that single functions are well protected, but not the interplay of modules, threads and platforms.
- **Which gaps or misleading results matter most?** Demonstrated: the test for declaration lines passes although the values are wrong (findings 20 and 5), and the out-of-memory test treats sanitizer reports as expected (finding 18). Missing evidence: `backtrace_print()` with MOREDATA (finding 21), threads (finding 22) and loaded modules (finding 23).

## 2. Scope & methodology

**Depth.** 84 files were ranked: 78 read in full, 5 skimmed, 1 not reviewed. The largest files and the test code were first read completely by separate review passes. Every candidate from these passes was then checked again at the cited source lines before it was included; candidates without a feasible path were dropped.

**Technical context**

- **Dialect and ABI.** C17 without compiler extensions as language mode, but with GCC/Clang built-ins and attributes. Atomics use the `__atomic` and `__sync` built-ins, not `<stdatomic.h>`.
- **Ownership.** A state is never released, by documented design. Views of files stay mapped when published data points into them. Memory that stays with the state is therefore not reported as a leak.
- **Error handling.** Functions return 0 and report through a callback. The public functions promise at least one callback, `backtrace_syminfo()` exactly one.
- **Concurrency.** Optional, by the flag THREADED: lists that only grow, compare and swap, and lazily loaded units. On Windows the system additionally calls the library when a DLL is loaded.
- **Persistence.** The library only reads files.

**Evidence from tools**

| Check | Configured | Executed | Result |
|---|---|---|---|
| Build and unit tests on Linux (GCC 13 and 14, Clang 18 and 20, i386, arm64, -O0, LTO) | yes | CI run 51687411708 for the analyzed commit | success |
| Windows (UCRT64, CLANGARM64) | yes | same run | success |
| AddressSanitizer and UndefinedBehaviorSanitizer (preset `asan`) | yes | same run | success; limited by finding 18 |
| macOS 15 | yes | same run | not finished when last checked, no runner assigned (status queued) |
| clang-tidy (preset `tidy`) | yes | same run | success |
| CodeQL | yes | run for the analyzed commit | success |
| Fuzzing, four targets | yes, nightly | not checked for this commit | unknown |
| ThreadSanitizer, big-endian host, AIX, musl, BSD | no | no | — |
| Local builds, tests or reproductions | — | no, not authorized | — |

A successful run supports only the paths it exercised.

**Known decisions, not reported as findings.** Debug links in PE files (upstream issue 173), dSYM of macOS application bundles (upstream issue 126), modules that are loaded later on ELF and macOS, unloading of a DLL that contains the library itself, and the absence of fuzz targets for Mach-O, PE and XCOFF.

**Limits.** Statements about compilers, linkers and system interfaces that the repository does not document are from general knowledge and are marked by a lower confidence or as open questions. Frequencies in practice were not measured.

**Coverage of the risk paths**

| Risk path | Test | Asserted outcome | Finding |
|---|---|---|---|
| `backtrace_print()` with MOREDATA | No test found within the searched scope | — | 21 |
| MOREDATA with inlined frames | `./libbacktrace/libbacktrace/moredata.test.c:165` | Frames only; declaration line not compared | 20 |
| First use by several threads | `./libbacktrace/libbacktrace/threads.test.c:74` | Right frames in ten threads; overlap not forced, no failing thread | 22 |
| Failing allocation, `alloc.c` | `./libbacktrace/libbacktrace/alloc.test.c`, `./libbacktrace/libbacktrace/dwarf_forms.test.c:338`, reader tests | No crash, some error reported | 18, 62, 63 |
| Failing allocation, `mmap.c` | No test found within the searched scope | — | 74 |
| Short read in `read.c` | No test found within the searched scope | File that is too short is tested: `./libbacktrace/libbacktrace/state.test.c:60` | 74 |
| More skipped frames than the stack has | No test found within the searched scope | — | 74 |
| Second call after a failure | `./libbacktrace/libbacktrace/state.test.c:45` | Only: no symbol callback | 67 |
| NULL as error callback | `./libbacktrace/libbacktrace/error_callback.test.c:69` | Return values, no crash | — |
| DWARF versions, formats, byte orders | `./libbacktrace/libbacktrace/dwarf_forms.test.c:95` | Exact file, line and function | — |
| DWARF type units, discarded line sequences | No test found within the searched scope | — | 73 |
| Damaged DWARF | `./libbacktrace/libbacktrace/dwarf_forms.test.c:299`, `./libbacktrace/libbacktrace/dwarf.fuzz.c` | Ends without a crash | — |
| zlib, zstd and LZMA, usual forms | `./libbacktrace/libbacktrace/elf/elf_zlib.test.c`, `./libbacktrace/libbacktrace/elf/elf_zstd.test.c`, `./libbacktrace/libbacktrace/elf/elf_lzma.test.c` | Exact bytes; damage | — |
| zstd and LZMA, unusual forms | No test found within the searched scope | — | 72 |
| Debug link, build ID, dwz, minidebuginfo | `./libbacktrace/libbacktrace/elf/elf.test.c:360`, 459, 518 and processed programs | Names from the separate files | 64, 65 |
| Damaged separate debug file | No test found within the searched scope | Wrong checksum is tested: `./libbacktrace/libbacktrace/elf/elf.test.c:360` | — |
| Fat files and dSYM | `./libbacktrace/libbacktrace/macho/macho.test.c:234`, 249 | Right slice, right and wrong UUID | — |
| Loaded DLLs, AIX archives and libraries | No test found within the searched scope | — | 23 |
| Fallback of the sort function | `./libbacktrace/libbacktrace/sort.test.c:42` | Two elements only | 71 |

Searched scope: all `*.test.c` and `*.fuzz.c` of the package, its test helpers, scripts and CMake files, by complete reading and text search.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---|---|---|---|---|
| Runtime defect | 0 | 4 | 13 | 37 | 54 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Test defect | 0 | 0 | 3 | 10 | 13 |
| Coverage gap | 0 | 0 | 3 | 4 | 7 |
| Maintainability risk | 0 | 0 | 0 | 1 | 1 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Total** | **0** | **4** | **19** | **52** | **75** |

- **Runtime defects** 54
- **Open questions** 5, not included above
- **Systemic patterns** 6, not included above
- **Test assessment** in scope (variant a)

No build/link defect and no convention deviation was found within the reviewed scope.

## 4. File-ranking table

| File | Score | Rationale and portions examined | Review depth achieved |
|---|---|---|---|
| `./libbacktrace/libbacktrace/dwarf.c` | 5 | DWARF 2 to 5 reader, lazy loading with atomics, all size and offset calculations | full |
| `./libbacktrace/libbacktrace/elf/elf.c` | 5 | ELF loading, separate debug files, zlib, zstd and LZMA decoders. Predefined decoder tables only spot-checked | full |
| `./libbacktrace/libbacktrace/fileline.c` | 5 | Initialization of the state, shared between threads | full |
| `./libbacktrace/libbacktrace/mmap.c` | 5 | Allocator with free list and lock, used on every path | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff.c` | 5 | PE/COFF loading, module list, load notification | full |
| `./libbacktrace/libbacktrace/xcoff/xcoff.c` | 5 | XCOFF loading, archives, line numbers, list shared with DWARF | full |
| `./libbacktrace/libbacktrace/macho/macho.c` | 5 | Mach-O loading, fat files, dSYM | full |
| `./libbacktrace/libbacktrace/backtrace.c` | 4 | Unwinding, skipped frames, MOREDATA wrappers | full |
| `./libbacktrace/libbacktrace/backtrace.h` | 4 | Public contract; checked against all implementations | full |
| `./libbacktrace/libbacktrace/private/internal.h` | 4 | State, atomics, vectors, interfaces between the parts | full |
| `./libbacktrace/libbacktrace/alloc.c` | 4 | Allocator without mmap | full |
| `./libbacktrace/libbacktrace/mmapio.c` | 4 | File views with mmap | full |
| `./libbacktrace/libbacktrace/read.c` | 4 | File views without mmap | full |
| `./libbacktrace/libbacktrace/sort.c` | 4 | Sorting of all search tables | full |
| `./libbacktrace/CMakeLists.txt` | 4 | Selection of sources, visibility, options | full |
| `./libbacktrace/cmake/libbacktrace-configure-checks.cmake` | 4 | Feature macros that select code | full |
| `./libbacktrace/cmake/libbacktrace-unit-tests.cmake` | 4 | Registration of the tests | full |
| `./libbacktrace/libbacktrace/backtrace.test.c` | 4 | Main test, run in many processed forms | full |
| `./libbacktrace/libbacktrace/dwarf.test.c` | 4 | DWARF reader with the program's own data | full |
| `./libbacktrace/libbacktrace/dwarf_forms.test.c` | 4 | Versions, formats, damage, failing allocations | full |
| `./libbacktrace/libbacktrace/elf/elf.test.c` | 4 | Generated ELF files, debug links, build IDs, dwz | full |
| `./libbacktrace/libbacktrace/elf/elf_lzma.test.c` | 4 | LZMA samples and damage | full |
| `./libbacktrace/libbacktrace/elf/elf_zlib.test.c` | 4 | zlib samples and damage | full |
| `./libbacktrace/libbacktrace/elf/elf_zstd.test.c` | 4 | zstd samples and damage | full |
| `./libbacktrace/libbacktrace/macho/macho.test.c` | 4 | Generated Mach-O files | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff.test.c` | 4 | Generated PE files | full |
| `./libbacktrace/libbacktrace/xcoff/xcoff.test.c` | 4 | Generated XCOFF files | full |
| `./libbacktrace/libbacktrace/threads.test.c` | 4 | Only concurrent test | full |
| `./libbacktrace/libbacktrace/testing/dwarf_unit.c` | 4 | Generator for DWARF units; decides what is tested | full |
| `./libbacktrace/libbacktrace/testing/object_file.c` | 4 | Checks and damage loops of all reader tests | full |
| `./libbacktrace/libbacktrace/testing/instrumented_alloc.c` | 4 | Makes allocations fail | full |
| `./libbacktrace/tools/run_alloc_test.sh` | 4 | Verdict of the out-of-memory test | full |
| `./libbacktrace/tools/process_test_binary.sh` | 4 | Produces the processed test programs | full |
| `./libbacktrace/libbacktrace/atomic.c` | 3 | Atomic helpers | full |
| `./libbacktrace/libbacktrace/simple.c` | 3 | Simple unwinding | full |
| `./libbacktrace/libbacktrace/print.c` | 3 | Printing | full |
| `./libbacktrace/libbacktrace/posix.c` | 3 | Opening and closing files | full |
| `./libbacktrace/libbacktrace/state.c` | 3 | Creation of the state | full |
| `./libbacktrace/libbacktrace/private/platform_config.h` | 3 | Platform macros | full |
| `./libbacktrace/cmake/libbacktrace-test-functions.cmake` | 3 | Test functions and environment | full |
| `./libbacktrace/libbacktrace/alloc.test.c` | 3 | Out-of-memory test | full |
| `./libbacktrace/libbacktrace/moredata.test.c` | 3 | MOREDATA | full |
| `./libbacktrace/libbacktrace/symtab.test.c` | 3 | Symbol lookup | full |
| `./libbacktrace/libbacktrace/stripped.test.c` | 3 | Symbols only | full |
| `./libbacktrace/libbacktrace/print.test.c` | 3 | Printing | full |
| `./libbacktrace/libbacktrace/sort.test.c` | 3 | Sorting | full |
| `./libbacktrace/libbacktrace/state.test.c` | 3 | Unreadable files | full |
| `./libbacktrace/libbacktrace/error_callback.test.c` | 3 | NULL error callback | full |
| `./libbacktrace/libbacktrace/mmap.test.c` | 3 | Allocator | full |
| `./libbacktrace/libbacktrace/fileline.test.c` | 3 | Locked allocator | full |
| `./libbacktrace/libbacktrace/dwarf.fuzz.c` | 3 | DWARF fuzz target | full |
| `./libbacktrace/libbacktrace/testing/testlib.c` | 3 | Callbacks and checks | full |
| `./libbacktrace/libbacktrace/testing/fuzz_alloc.c` | 3 | Allocator of the fuzz targets | full |
| `./libbacktrace/fuzz/regression_main.c` | 3 | Replay of the fuzz corpus | full |
| `./libbacktrace/tests/basics/driver.c` | 3 | Test of the installed package | full |
| `./libbacktrace/libbacktrace/unknown/unknown.c` | 2 | Reader for unknown formats | full |
| `./libbacktrace/libbacktrace/nounwind.c` | 2 | Replacement without unwinder | full |
| `./libbacktrace/libbacktrace/private/filenames.h` | 2 | Path macros | full |
| `./libbacktrace/libbacktrace/elf/elf_lzma.fuzz.c` | 2 | LZMA fuzz target | full |
| `./libbacktrace/libbacktrace/elf/elf_zlib.fuzz.c` | 2 | zlib fuzz target | full |
| `./libbacktrace/libbacktrace/elf/elf_zstd.fuzz.c` | 2 | zstd fuzz target | full |
| `./libbacktrace/libbacktrace/unknown/unknown.test.c` | 2 | Unknown format | full |
| `./libbacktrace/libbacktrace/format.test.c` | 2 | Detection of the file format | full |
| `./libbacktrace/libbacktrace/private/platform_config.test.c` | 2 | Platform macros | full |
| `./libbacktrace/tools/install_debuginfo_for_buildid.sh` | 2 | Installs debug files for tests | full |
| `./libbacktrace/libbacktrace/testing/dwarf_unit.h` | 2 | Options of the DWARF generator | full |
| `./libbacktrace/libbacktrace/testing/object_file.h` | 2 | Interface of the test helper | full |
| `./libbacktrace/cmake/libbacktrace-fuzz-targets.cmake` | 2 | Fuzz targets | skimmed |
| `./libbacktrace/cmake/libbacktrace-expect-compile-error.cmake` | 2 | Tests for expected compile errors | skimmed |
| `./libbacktrace/libbacktrace/elf/CMakeLists.txt` | 2 | Registers the sources and tests of the reader | full |
| `./libbacktrace/libbacktrace/macho/CMakeLists.txt` | 2 | Registers the sources and tests of the reader | full |
| `./libbacktrace/libbacktrace/pecoff/CMakeLists.txt` | 2 | Registers the sources and tests of the reader | full |
| `./libbacktrace/libbacktrace/xcoff/CMakeLists.txt` | 2 | Registers the sources and tests of the reader | full |
| `./libbacktrace/libbacktrace/unknown/CMakeLists.txt` | 2 | Registers the sources and tests of the reader | full |
| `./libbacktrace/libbacktrace/backtrace_supported.h.in` | 2 | Template: macros for the caller | full |
| `./libbacktrace/libbacktrace/private/config.h.in` | 2 | Template: feature macros | full |
| `./libbacktrace/cmake/libbacktrace-config.cmake.in` | 2 | Template of the package configuration | full |
| `./libbacktrace/tests/CMakeLists.txt` | 2 | Registers the package test | full |
| `./libbacktrace/libbacktrace/private/platform_config_not_included.c` | 1 | Input of a compile-error test | full |
| `./libbacktrace/libbacktrace/version.h.in` | 1 | Template: version numbers | full |
| `./libbacktrace/libbacktrace/testing/testlib.h` | 1 | Declarations | skimmed |
| `./libbacktrace/libbacktrace/testing/fuzz_alloc.h` | 1 | Declarations | skimmed |
| `./libbacktrace/libbacktrace/testing/fileline_other_directory.c` | 1 | One function for a test | skimmed |
| `./libbacktrace/cmake/libbacktrace-api-docs.cmake` | 1 | API documentation, no effect on the library | not reviewed |

All 33 files with a score of 4 or 5 were read in full, so none is incomplete. In `./libbacktrace/libbacktrace/elf/elf.c` the constant tables of the zlib and zstd decoders were only spot-checked; an error in a single table value would not have been noticed here.

## 5. Findings

### 🔴 Critical

None found within the reviewed scope.

### 🟠 High

- [x] **1.** `./libbacktrace/libbacktrace/print.c:58` — High · high · Runtime defect · undefined behavior
  - **Symptom → cause** — `backtrace_print()` with a state created with MOREDATA uses the wrong struct. `print_callback` casts `data` to `struct print_data *`, but with that flag it receives a `struct backtrace_moredata *`.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:58-62` says that the callbacks get a `struct backtrace_moredata` when the flag is set; `./libbacktrace/libbacktrace/backtrace.h:147-155` documents `backtrace_print()` for any state and names no exception.
  - **Feasible path** — `backtrace_print()` `./libbacktrace/libbacktrace/print.c:82` → `backtrace_full()` → `backtrace_pcinfo()` `./libbacktrace/libbacktrace/backtrace.c:122` → callback with `&md` → `./libbacktrace/libbacktrace/print.c:58`; then `fprintf(pdata->f, …)` `./libbacktrace/libbacktrace/print.c:68` or `backtrace_syminfo(pdata->state, …)` `./libbacktrace/libbacktrace/print.c:63`. `print_syminfo_callback` has the same cast at `./libbacktrace/libbacktrace/print.c:44`.
  - **Trigger and premises** — `flags` contains 2. No special input is needed. On LP64 `pdata->f` overlays `backtrace_data`, so a pointer to the `print_data` on the stack is used as a `FILE *`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Undefined behavior at the first reported frame, on every call. A crash is the likely form, inside a function that is often called while reporting another failure.
  - **Rating rationale** — Every call with this documented combination is affected, but the flag is new and opt-in, which keeps it below Critical. Confidence is high because both sides of the cast are in the source.
  - **Fix strategy** — Take the user pointer out of the struct when the state has MOREDATA, in both print callbacks, and add a test for the combination.

- [x] **2.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:450` — High · high · Runtime defect · correctness
  - **Symptom → cause** — On Windows an address outside the executable gets the name of the executable's last function. The symbol list ends with a sentinel at `UINTPTR_MAX`, and the search accepts everything between the last symbol and the sentinel.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:192-195`: an address that is not in the table must be reported with a NULL `symname`.
  - **Feasible path** — `backtrace_syminfo()` → `coff_syminfo` walks the modules in list order; the executable is added first (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1006`) → `coff_symbol_search` returns 0 for its last entry (`./libbacktrace/libbacktrace/pecoff/pecoff.c:503-516`), so the modules after it are never searched. The DWARF reader's fallback to the symbol table takes the same path.
  - **Trigger and premises** — An executable with COFF symbols that is loaded below the DLLs, and a PC in any DLL, such as the system frames at the base of each thread's stack.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A wrong function name is reported as if it were right, with a huge offset. Symbols of loaded DLLs cannot be found for such addresses.
  - **Rating rationale** — It occurs in ordinary Windows backtraces and gives no hint of an error. No data of the calling program is damaged. High confidence from the comparison function and the list order.
  - **Fix strategy** — Bound each module's table by the size of its image, and report no symbol beyond it.

- [x] **3.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:896` — High · high · Runtime defect · lifetime & memory
  - **Symptom → cause** — Symbol names can be read after they were freed. The symbol table is published in the state's list first; if a later step fails, the cleanup releases the string table that the published names point into. XCOFF has the same order.
  - **Violated contract or invariant** — Invariant in the same file: a published `coff_syminfo_data` is read for the lifetime of the state, and `str_view` holds its long names (`./libbacktrace/libbacktrace/pecoff/pecoff.c:802-812`). C17 6.2.4p2: use after the end of lifetime is undefined.
  - **Feasible path** — `backtrace_initialize()` → `coff_add()` for a DLL publishes at `./libbacktrace/libbacktrace/pecoff/pecoff.c:812`, fails at line 852, 858 or 884 and releases the view at 896. The caller ignores the result but uses `module_found_sym` (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1039-1043`). A later `backtrace_syminfo()` compares and returns the names. The load notification does the same at `./libbacktrace/libbacktrace/pecoff/pecoff.c:951`. XCOFF: publication `./libbacktrace/libbacktrace/xcoff/xcoff.c:1225`, release `./libbacktrace/libbacktrace/xcoff/xcoff.c:1354`, result ignored `./libbacktrace/libbacktrace/xcoff/xcoff.c:1534-1539`.
  - **Trigger and premises** — A module with a valid symbol table whose DWARF sections cannot be read or parsed, or an allocation failure at that point. On Windows the view is heap memory (`read.c` with `alloc.c`), so it is really freed.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The caller's callback receives a dangling `symname`: garbage text or a crash.
  - **Rating rationale** — Rare but reachable lifetime error with one damaged DLL. High confidence: publication, release and later use are all explicit.
  - **Fix strategy** — Publish the symbols only after all steps have succeeded, or keep the string table once it has been published.

- [x] **4.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:1015` — High · medium · Runtime defect · undefined behavior
  - **Symptom → cause** — On AIX two different structs share one list. Files with DWARF add a `struct dwarf_data`, files with only XCOFF line numbers add a `struct xcoff_fileline_data`, both to `state->fileline_data`. The lookup function of the last module then reads all entries as its own type.
  - **Violated contract or invariant** — Implicit invariant of `state->fileline_data`: all entries have the type that `fileline_fn` expects. The layouts differ after the first member (`./libbacktrace/libbacktrace/xcoff/xcoff.c:343-356`, `./libbacktrace/libbacktrace/dwarf.c:681-703`).
  - **Feasible path** — `backtrace_initialize()` → `xcoff_add()` for the program, then for each library with the same `fileline_fn` pointer (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1566-1574`). `./libbacktrace/libbacktrace/xcoff/xcoff.c:1305` adds a DWARF entry, `./libbacktrace/libbacktrace/xcoff/xcoff.c:1327-1331` an XCOFF entry and overwrites the function. The next `backtrace_pcinfo()` walks the mixed list.
  - **Trigger and premises** — AIX build with `loadquery()`, and a process in which one module has DWARF and another only traditional line numbers.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Reads through members of the wrong type: undefined behavior with wild pointers, normally a crash in the lookup.
  - **Rating rationale** — Any process with such a mix fails on lookup. Confidence is medium because AIX is not built in CI and the frequency of the mix is unknown.
  - **Fix strategy** — Use separate lists for the two formats, or tag the entries, and ask both readers in turn.

### 🟡 Medium

- [x] **5.** `./libbacktrace/libbacktrace/dwarf.c:4259` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — With MOREDATA, every frame of an inlined call chain gets the declaration line of another function. The value is handed from frame to frame like the call position, although it belongs to the function itself.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:229-231`: `backtrace_decl_lineno` is the line of the start of the function's declaration or definition.
  - **Feasible path** — `backtrace_pcinfo()` → `dwarf_lookup_pc` starts with the value of the outermost function (`./libbacktrace/libbacktrace/dwarf.c:4526`) → `report_inlined_functions` reports the inlined function with it (`./libbacktrace/libbacktrace/dwarf.c:4258-4259`) and passes the inlined function's own line outwards (`./libbacktrace/libbacktrace/dwarf.c:4269`) → `./libbacktrace/libbacktrace/dwarf.c:4534`.
  - **Trigger and premises** — Flag 2 and a PC inside an inlined function, which is normal in optimized builds. For main ← test2 ← f12 ← f13: f13 gets main's line, f12 gets f13's, test2 gets f12's, main gets test2's.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The field is wrong for all frames of the chain. File, line and function name are right.
  - **Rating rationale** — It happens for every inlined frame, but only in one additional, opt-in field.
  - **Fix strategy** — Report each inlined function with its own declaration line and stop passing the value outwards.

- [x] **6.** `./libbacktrace/libbacktrace/fileline.c:332` — Medium · high · Runtime defect · concurrency
  - **Symptom → cause** — One failing thread disables a THREADED state for good, although another thread has initialized it. The failure flag is set without looking at the other thread's result. The other thread can then return 0 without any callback. The flag and the function pointers are also read without atomic access.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:54-56` promises simultaneous use with appropriate atomic operations; `./libbacktrace/libbacktrace/backtrace.h:160-164` promises at least one callback. C17 5.1.2.4p25: unsynchronized conflicting access is a data race.
  - **Feasible path** — Thread A finishes `fileline_initialize()` (`./libbacktrace/libbacktrace/fileline.c:340`). Thread B, which started at the same time, fails and stores 1 at `./libbacktrace/libbacktrace/fileline.c:332`. A reads the flag plainly at `./libbacktrace/libbacktrace/fileline.c:362` or `./libbacktrace/libbacktrace/fileline.c:382` and returns 0. All later calls report `failed to read executable information` (`./libbacktrace/libbacktrace/fileline.c:232-234`).
  - **Trigger and premises** — First use by two threads at once, and a failure that hits only one, such as no free file descriptor or no memory. The plain reads at `./libbacktrace/libbacktrace/fileline.c:362`, 366, 382 and 386 race with the atomic stores in every overlapping first use.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No backtraces for the rest of the process after a temporary problem in one thread. The race is formally undefined behavior; no wrong value from it was shown.
  - **Rating rationale** — Needs overlap plus a temporary failure, but the effect is permanent.
  - **Fix strategy** — Let a failure count only if no other thread has succeeded, and read the shared fields with the existing atomic helpers.

- [x] **7.** `./libbacktrace/libbacktrace/elf/elf.c:6167` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — `backtrace_syminfo()` can report that there is no symbol table although the program has one. Each module resets the shared `found_sym`, so only the last module counts.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:192-195`: the function needs a symbol table and otherwise reports a found or unknown symbol. The neighboring variable `found_dwarf` is kept per module and only merged (`./libbacktrace/libbacktrace/elf/elf.c:6989-6993`), which shows the intent.
  - **Feasible path** — `backtrace_initialize()` adds the program and its symbols → `phdr_callback` calls `elf_add()` for each library with `pd->found_sym` (`./libbacktrace/libbacktrace/elf/elf.c:6988`) → reset at `./libbacktrace/libbacktrace/elf/elf.c:6167` → after the loop `elf_nosyms` is installed (`./libbacktrace/libbacktrace/elf/elf.c:7039-7051`).
  - **Trigger and premises** — The last module that `dl_iterate_phdr()` delivers can be opened but fails to load or has no symbol table, for example because its section headers were removed.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No symbol names for the whole process. The DWARF reader's fallback to symbol names and the symbol-only mode are lost too.
  - **Rating rationale** — Ordinary libraries keep `.dynsym`, so the trigger is uncommon; the loss is complete and permanent.
  - **Fix strategy** — Give each module its own flag and merge the results, as is done for `found_dwarf`.

- [x] **8.** `./libbacktrace/libbacktrace/elf/elf.c:6577` — Medium · high · Runtime defect · robustness
  - **Symptom → cause** — A damaged separate debug file disables the state although the program itself is readable. As soon as a debug file has been opened, its result replaces that of the program.
  - **Violated contract or invariant** — `./docs/usage.md:103-104`: without debug information the functions fall back to the symbol table.
  - **Feasible path** — `backtrace_initialize()` → `elf_add()` for the program → debug file by build ID (`./libbacktrace/libbacktrace/elf/elf.c:6565-6585`) or debug link (`./libbacktrace/libbacktrace/elf/elf.c:6597-6614`) → its failure is returned → `./libbacktrace/libbacktrace/elf/elf.c:7023` returns 0 → the state is marked as failed.
  - **Trigger and premises** — A truncated or damaged file under the build ID path, or a matching debug link file that cannot be parsed, for a program that is not position-independent. For PIEs and libraries only that module loses its data.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No file, line or symbol from this state, although the program's own symbol table is intact.
  - **Rating rationale** — Limited to damaged debug files; the consequence is a complete loss for the process.
  - **Fix strategy** — On failure of the debug file, continue with the program's own sections.

- [x] **9.** `./libbacktrace/libbacktrace/elf/elf.c:6577` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — The common debug file made by dwz is searched relative to the working directory if the reference is in a separate debug file. The recursive call passes an empty file name, so there is no directory to resolve against. An absolute name is always combined with a prefix and never tried as it is.
  - **Violated contract or invariant** — A relative `.gnu_debugaltlink` name refers to the file that contains it. The project's test setup confirms the deviation: `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:275-278` with the comment at `./libbacktrace/cmake/libbacktrace-test-functions.cmake:107-109`.
  - **Feasible path** — `elf_add()` opens the debug file and calls itself with `""` (`./libbacktrace/libbacktrace/elf/elf.c:6577`, `./libbacktrace/libbacktrace/elf/elf.c:6606`) → `.gnu_debugaltlink` is resolved with that name (`./libbacktrace/libbacktrace/elf/elf.c:6627`) → `prefix` is empty (`./libbacktrace/libbacktrace/elf/elf.c:1012-1020`).
  - **Trigger and premises** — A program with a separate debug file that dwz has processed, started in any directory other than that of the debug file.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — References into the common file stay unresolved: missing function names, or errors for the units concerned.
  - **Rating rationale** — Plausible for distribution packages with separate debug files; the program's basic function is unaffected. High confidence: the tests need a fixed working directory for it.
  - **Fix strategy** — Pass the real path of the debug file on, and try absolute names unchanged first.

- [x] **10.** `./libbacktrace/libbacktrace/elf/elf.c:553` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — Some addresses inside a function get no symbol name. The binary search assumes disjoint symbols, but equal start addresses have no tie-break and nested symbols are not handled.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:181-182`: NULL means that the symbol could not be found. C17 7.22.5.1 also requires the array to be partitioned consistently with the comparison.
  - **Feasible path** — `elf_initialize_syminfo` sorts by address only (`./libbacktrace/libbacktrace/elf/elf.c:549-560`, `./libbacktrace/libbacktrace/elf/elf.c:691`) → `elf_syminfo` searches with `elf_symbol_search` (`./libbacktrace/libbacktrace/elf/elf.c:566-579`), which moves right past a symbol of size 0 or past an inner symbol that ended earlier, and never comes back to the enclosing one.
  - **Trigger and premises** — A sized function with an alias of size 0 at the same address (common in assembler code), or a function symbol inside the range of another one, and an unlucky position in the search.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — `symname` is NULL although a covering symbol exists.
  - **Rating rationale** — Limited to unusual symbol layouts and visible as a missing name, not as a wrong one.
  - **Fix strategy** — Sort equal addresses by size and look back for an enclosing symbol before giving up.

- [x] **11.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1039` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — On Windows, line information of DLLs is ignored if the executable has none. The function delivered for each DLL is stored in a variable that is never read.
  - **Violated contract or invariant** — The module loop exists to add the DLLs' data; the ELF and Mach-O readers take over a module's function (`./libbacktrace/libbacktrace/elf/elf.c:6989-6993`, `./libbacktrace/libbacktrace/macho/macho.c:1203-1205`).
  - **Feasible path** — `backtrace_initialize()` → `coff_add(…, &module_fileline_fn, …)` `./libbacktrace/libbacktrace/pecoff/pecoff.c:1039` → result unused → `*fileline_fn = coff_fileline_fn` (`./libbacktrace/libbacktrace/pecoff/pecoff.c:1093-1095`), which is `coff_nodebug`. `dll_notification` drops its results too (`./libbacktrace/libbacktrace/pecoff/pecoff.c:951`).
  - **Trigger and premises** — An executable without DWARF, such as one built with another compiler, that loads a DLL with DWARF.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Every line lookup reports `no debug info`, although the DLL's data was read and stored.
  - **Rating rationale** — A typical plugin arrangement, but the error is reported and symbol lookups are not affected.
  - **Fix strategy** — Take over the function of a module that delivers DWARF, as the other readers do.

- [x] **12.** `./libbacktrace/libbacktrace/dwarf.c:2728` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — References between units resolve to the wrong place if a DWARF 5 file has type units. Such units are skipped without adding their length to the running offset.
  - **Violated contract or invariant** — `low_offset` and `high_offset` of a unit are offsets from the start of `.debug_info` (assigned at `./libbacktrace/libbacktrace/dwarf.c:2780-2782`, used so at `./libbacktrace/libbacktrace/dwarf.c:3647-3652`).
  - **Feasible path** — `build_address_map` skips the type unit (`./libbacktrace/libbacktrace/dwarf.c:2726-2729`) → all later units get offsets that are too small → `read_referenced_name_from_attr` looks up `DW_FORM_ref_addr` with `find_unit` (`./libbacktrace/libbacktrace/dwarf.c:3645-3654`).
  - **Trigger and premises** — DWARF 5 with type units (`-fdebug-types-section`) and a later unit that refers to another one, as link-time optimization or dwz produces. One type unit of 0x80 bytes moves a reference to 0x200 to the entry at 0x280.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong or missing function names, or errors about invalid abbreviations that drop the unit's functions.
  - **Rating rationale** — Two special options must come together, but the result can be a wrong name without an error.
  - **Fix strategy** — Advance the running offset for every unit, also for the skipped ones.

- [x] **13.** `./libbacktrace/libbacktrace/dwarf.c:3385` — Medium · medium · Runtime defect · correctness
  - **Symptom → cause** — In position-independent files, line entries of functions that the linker discarded mix with those of live functions. Their addresses start at 0 and get the base address added like all others.
  - **Violated contract or invariant** — The project's own rule for unit ranges: a range at the linker's placeholder address is left out (`./libbacktrace/libbacktrace/dwarf.c:1571-1582`). The line table has no such check.
  - **Feasible path** — `DW_LNE_set_address` delivers 0 (`./libbacktrace/libbacktrace/dwarf.c:3385`) → `add_line` stores base + offset (`./libbacktrace/libbacktrace/dwarf.c:2885`) → sorted together with the live entries (`./libbacktrace/libbacktrace/dwarf.c:3597`) → `line_search` returns the last entry at or before the PC (`./libbacktrace/libbacktrace/dwarf.c:4438`).
  - **Trigger and premises** — PIE or shared library, `--gc-sections` or a duplicate COMDAT section, a discarded function larger than the offset of the first code address, and a live function of the same unit below that size.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong file and line with the right function name, without an error.
  - **Rating rationale** — Needs a large discarded function and an unlucky layout. Confidence is medium because the frequency in real files was not measured.
  - **Fix strategy** — Drop line sequences that start at a placeholder address, using the existing rule for ranges.

- [x] **14.** `./libbacktrace/libbacktrace/elf/elf.c:5704` — Medium · high · Runtime defect · robustness
  - **Symptom → cause** — The LZMA decoder never ends for one damaged input. A match distance of 0xffffffff wraps to 0 when 1 is added, passes the range check and leads to a copy loop that copies 0 bytes each time.
  - **Violated contract or invariant** — Damaged input must end with an error: `./libbacktrace/libbacktrace/elf/elf_lzma.fuzz.c` states for the decoder that it ends and stays inside its buffers, and the function's return value 0 stands for corrupt data.
  - **Feasible path** — First lookup → `elf_add()` → `elf_uncompress_lzma` (`./libbacktrace/libbacktrace/elf/elf.c:6653`) → distance slot 63 with all bits set (`./libbacktrace/libbacktrace/elf/elf.c:5678-5699`) → check at `./libbacktrace/libbacktrace/elf/elf.c:5704` passes → loop at `./libbacktrace/libbacktrace/elf/elf.c:5724-5732` with `copy` equal to 0.
  - **Trigger and premises** — A `.gnu_debugdata` section with the LZMA end marker inside an LZMA2 chunk. All checksums of the container can be valid, because the data is only verified after decoding.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The first backtrace call hangs with full CPU load, possibly in a crash handler.
  - **Rating rationale** — Random damage rarely produces this value, a deterministic input always does. The nightly fuzz target covers the function but no result for this case is known.
  - **Fix strategy** — Compare the distance without adding 1, so that the end marker is rejected.

- [x] **15.** `./libbacktrace/libbacktrace/dwarf.c:4446` — Medium · medium · Runtime defect · concurrency
  - **Symptom → cause** — Two threads can write and read a cached file name without synchronization. `abs_filename` is tested, set and used with plain accesses.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:54-56`: with THREADED the library uses appropriate atomic operations. The neighboring cached fields do (`./libbacktrace/libbacktrace/dwarf.c:4415-4419`). C17 5.1.2.4p25.
  - **Feasible path** — `backtrace_pcinfo()` in two threads → `dwarf_lookup_pc` → no line entry covers the PC (`./libbacktrace/libbacktrace/dwarf.c:4440`) → `./libbacktrace/libbacktrace/dwarf.c:4446-4476`.
  - **Trigger and premises** — THREADED, a PC inside a unit's range but before its first line entry, and an overlapping first lookup.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Data race and therefore undefined behavior. On weakly ordered processors such as arm64 a thread can see the pointer before the text; otherwise one string is leaked.
  - **Rating rationale** — The lookup position is unusual, the overlap is not. Confidence in a visible effect is medium.
  - **Fix strategy** — Publish the pointer with the atomic store and load that the other cached fields use.

- [x] **16.** `./libbacktrace/libbacktrace/read.c:47` — Medium · high · Runtime defect · persistence & I/O
  - **Symptom → cause** — After a short `read()` the file contents in memory are wrong, but the function reports success. Each further read writes to the start of the buffer again instead of behind the data already read.
  - **Violated contract or invariant** — POSIX `read()` may return fewer bytes than requested; the loop itself is written for that case. The view must hold the requested file range (`./libbacktrace/libbacktrace/private/internal.h`, `backtrace_get_view`).
  - **Feasible path** — Any reader → `backtrace_get_view()` → `./libbacktrace/libbacktrace/read.c:45-57`; the second pass overwrites the start and the end of the buffer stays uninitialized.
  - **Trigger and premises** — Builds without `mmap()`, such as Windows and the platform switch for `read.c`, and a read that returns less than requested, for example from a network file system or for a very large request.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Symbol and debug data are garbage without an error from this function; later checks may or may not notice.
  - **Rating rationale** — Local files rarely deliver short reads, which keeps this below High. The error itself is unambiguous.
  - **Fix strategy** — Continue behind the bytes already read, and repeat a read that a signal interrupted.

- [x] **17.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1065` — Medium · medium · Runtime defect · concurrency
  - **Symptom → cause** — On Windows the library changes a state from another thread even if the state was created without THREADED. The load notification is registered in every case and then appends to the state's lists without synchronization.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:54-56`: without the flag only one thread at a time may access the state. The caller cannot keep this promise for the library's own callback.
  - **Feasible path** — First lookup → registration `./libbacktrace/libbacktrace/pecoff/pecoff.c:1053-1066` → another thread loads a DLL → `dll_notification` → `coff_add()` → `coff_add_syminfo_data` takes the branch without atomics (`./libbacktrace/libbacktrace/pecoff/pecoff.c:466-473`) while the owner reads the list or allocates.
  - **Trigger and premises** — Flags 0, a multithreaded Windows program that takes backtraces in one thread and loads a DLL in another at the same time.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Data race on the lists: lost entries or a read of partly written data.
  - **Rating rationale** — Requires overlap with a DLL load. Confidence is medium because the system interface is undocumented and its calling conditions were not tested.
  - **Fix strategy** — Register the notification only for THREADED states, or synchronize what it changes.

- [x] **18.** `./libbacktrace/tools/run_alloc_test.sh:48` — Medium · high · Test defect · test quality
  - **Symptom → cause** — Findings of the sanitizers count as an expected failure in the out-of-memory test. The script accepts exit status 1 and discards the output, and that is the status with which AddressSanitizer ends a program by default.
  - **Safeguarded behavior** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:210-217`: for each failing allocation the program ends without a crash.
  - **Misleading case** — In the preset `asan` a failing allocation leads to a heap overflow or a use after free; the report ends the program with status 1, `./libbacktrace/tools/run_alloc_test.sh:45` discards it, line 48 accepts it and the test passes. `-fno-sanitize-recover=undefined` gives undefined behavior the same status. The test environment changes no exit code (`./libbacktrace/cmake/libbacktrace-test-functions.cmake:22`).
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The one CI job that could find memory errors on out-of-memory paths cannot report them in this test.
  - **Rating rationale** — The case is deterministic once such an error exists, and these paths are otherwise tested only for generated object files. The default exit status of the sanitizers is from their documentation as known, not from a run.
  - **Fix strategy** — Give the sanitizers an exit status of their own that the script does not accept.

- [x] **19.** `./libbacktrace/tests/basics/driver.c:69` — Medium · high · Test defect · test quality
  - **Symptom → cause** — The test of the installed package would not notice four missing exports. It calls only `backtrace_create_state()` and `backtrace_full()`.
  - **Safeguarded behavior** — `./libbacktrace/tests/basics/driver.c:50-52`: it catches what the package forgets to install or export.
  - **Misleading case** — `LIBBACKTRACE_EXPORT` is lost on `backtrace_print()`, `backtrace_simple()`, `backtrace_pcinfo()` or `backtrace_syminfo()`. The library is built with hidden visibility, so users of the shared library no longer link. All jobs stay green, because the unit tests are built only for the static library.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A broken shared library could be released unnoticed.
  - **Rating rationale** — The claim is explicit and four of six public functions are not covered.
  - **Fix strategy** — Reference all public functions in the driver.

- [x] **20.** `./libbacktrace/libbacktrace/moredata.test.c:260` — Medium · high · Test defect · test quality
  - **Symptom → cause** — The test claims to check the declaration line of inlined functions but only stores it. The check exists for two frames that are not inlined.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/moredata.test.c:260-261`: the line of the declaration of each function, also of inlined ones.
  - **Misleading case** — `test2` fills `mdall` and never compares it (`./libbacktrace/libbacktrace/moredata.test.c:165-198`); only `test1` does, at `./libbacktrace/libbacktrace/moredata.test.c:134-139`. The wrong values of finding 5 therefore pass.
  - **Linked finding** — 5
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A real error in the library is hidden by a test that says it is covered.
  - **Rating rationale** — Inherits the severity of the error it lets pass.
  - **Fix strategy** — Compare the stored declaration lines in the test with inlined functions.

- [x] **21.** `./libbacktrace/libbacktrace/print.c:58` — Medium · high · Coverage gap · test quality
  - **Symptom → cause** — No test combines `backtrace_print()` with MOREDATA.
  - **Risk path** — `backtrace_print()` with flag 2, `./libbacktrace/libbacktrace/print.c:41-72`; see finding 1.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `backtrace_print(`, `| 2`, `moredata`.
  - **Result** — No test found within the searched scope. `./libbacktrace/libbacktrace/print.test.c:87` and `./libbacktrace/libbacktrace/print.test.c:103` use the flags THREADED and 0 only.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Finding 1 is not detected by any configuration.
  - **Rating rationale** — The gap hides an error that occurs on every call.
  - **Fix strategy** — Run the print test for all flag combinations.

- [x] **22.** `./libbacktrace/libbacktrace/threads.test.c:81` — Medium · high · Coverage gap · test quality
  - **Symptom → cause** — Races and a failing thread are practically untested.
  - **Risk path** — First use of a THREADED state by several threads, `./libbacktrace/libbacktrace/fileline.c:226-347` and `./libbacktrace/libbacktrace/dwarf.c:4369-4420`; findings 6, 15, 24 and 56.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `pthread`, `barrier`, `initialization_failed`; presets and workflows for `thread` sanitizers.
  - **Result** — One test starts ten threads without a barrier and for one round (`./libbacktrace/libbacktrace/threads.test.c:74-103`). It checks the frames, but it neither guarantees overlap nor lets one thread fail. No configuration with ThreadSanitizer was found.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Missing synchronization stays invisible, especially on x86-64 with its strong ordering.
  - **Rating rationale** — Thread safety is a documented promise with several findings behind it.
  - **Fix strategy** — Force the overlap, add a case with one failing thread and a job with ThreadSanitizer.

- [x] **23.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:1023` — Medium · high · Coverage gap · test quality
  - **Symptom → cause** — The code for loaded modules on Windows and AIX runs without checks.
  - **Risk path** — Module list and load notification on Windows (`./libbacktrace/libbacktrace/pecoff/pecoff.c:919-953`, `./libbacktrace/libbacktrace/pecoff/pecoff.c:1012-1048`); archives, `loadquery()` and the mixed list on AIX (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1400-1551`); findings 2, 3, 4, 11 and 17.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `dll`, `tlhelp`, `archive`, `bigaf`, `loadquery`; build workflow for AIX.
  - **Result** — No test found within the searched scope. The Windows jobs look only at the program's own symbols, and no CI job compiles the AIX part.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Three of the four High findings are in this code.
  - **Rating rationale** — A significant gap on supported platforms.
  - **Fix strategy** — Add a Windows test with a DLL of its own and an address in a system DLL; test the archive reader with generated files.

### 🟢 Low

- [x] **24.** `./libbacktrace/libbacktrace/elf/elf.c:7059` — Low · high · Runtime defect · concurrency
  - **Symptom → cause** — A thread without debug information can overwrite the lookup function of a thread that found some. The pointer is loaded, compared and stored in separate steps.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:54-56`; the parallel case for `syminfo_fn` uses compare and swap (`./libbacktrace/libbacktrace/elf/elf.c:7049`).
  - **Feasible path** — Both threads run `backtrace_initialize()`; one loads NULL at `./libbacktrace/libbacktrace/elf/elf.c:7056`, and stores its `elf_nodebug` at `./libbacktrace/libbacktrace/fileline.c:340` after the other stored `dwarf_fileline`. The same pattern is at `./libbacktrace/libbacktrace/macho/macho.c:1230`, `./libbacktrace/libbacktrace/pecoff/pecoff.c:1087-1095` and `./libbacktrace/libbacktrace/xcoff/xcoff.c:1594-1602`.
  - **Trigger and premises** — THREADED, overlapping first use, and a debug file that only one thread can open, for example for lack of file descriptors.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Line information stays unavailable for the process.
  - **Rating rationale** — Needs overlap and a temporary failure that is not reported as an error.
  - **Fix strategy** — Install the function with compare and swap and never replace a better one.

- [x] **25.** `./libbacktrace/libbacktrace/backtrace.c:176` — Low · high · Runtime defect · callbacks & async I/O
  - **Symptom → cause** — No callback runs if more frames are skipped than exist. Both functions count down and return 0; the result of the unwinder is ignored.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:113-114` and `./libbacktrace/libbacktrace/backtrace.h:135-136`: at least one call to either callback.
  - **Feasible path** — `backtrace_full()` `./libbacktrace/libbacktrace/backtrace.c:103-120`, or `backtrace_simple()` `./libbacktrace/libbacktrace/simple.c:48-51` and `./libbacktrace/libbacktrace/simple.c:83`.
  - **Trigger and premises** — `skip` greater than or equal to the stack depth, or an unwinder that stops at once.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The caller cannot tell an empty trace from a fault.
  - **Rating rationale** — Unusual argument, harmless result.
  - **Fix strategy** — Report an error if no frame was delivered.

- [x] **26.** `./libbacktrace/libbacktrace/simple.c:77` — Low · high · Runtime defect · numerics
  - **Symptom → cause** — `skip + 1` overflows for `INT_MAX`. The same expression is in `./libbacktrace/libbacktrace/print.c:82`.
  - **Violated contract or invariant** — C17 6.5p5: signed overflow is undefined; the header sets no upper limit for `skip`.
  - **Feasible path** — `backtrace_simple(state, INT_MAX, …)` → `./libbacktrace/libbacktrace/simple.c:77`.
  - **Trigger and premises** — `skip` equal to `INT_MAX`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Undefined behavior; with wrapping nothing is skipped.
  - **Rating rationale** — Only for an extreme argument.
  - **Fix strategy** — Limit the value before adding.

- [x] **27.** `./libbacktrace/libbacktrace/fileline.c:200` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — A Windows error code is passed on as an errno value. `strerror()` then gives an unrelated text.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:41`: if greater than 0, `errnum` is an errno value.
  - **Feasible path** — First lookup → `windows_get_executable_path()` fails → `GetLastError()` value (`./libbacktrace/libbacktrace/fileline.c:195`) → error callback; `./libbacktrace/libbacktrace/print.c:32-33` prints it with `strerror()`.
  - **Trigger and premises** — Windows, and `GetModuleFileNameA()` fails. A second error callback follows, because the loop goes on (`./libbacktrace/libbacktrace/fileline.c:309-317`).
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Misleading diagnosis.
  - **Rating rationale** — Rare failure, wrong text only.
  - **Fix strategy** — Pass 0 and put the system's code into the message.

- [x] **28.** `./libbacktrace/libbacktrace/macho/macho.c:277` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — The documented fallback to the symbol table exists only for ELF. The other three readers report an error if no module has line information.
  - **Violated contract or invariant** — `./docs/usage.md:103-104`: where debug information is missing, `backtrace_print()`, `backtrace_full()` and `backtrace_pcinfo()` fall back to the symbol table.
  - **Feasible path** — `backtrace_pcinfo()` → `macho_nodebug` (`./libbacktrace/libbacktrace/macho/macho.c:277-286`), `coff_nodebug` (`./libbacktrace/libbacktrace/pecoff/pecoff.c:200-208`) or `xcoff_nodebug` (`./libbacktrace/libbacktrace/xcoff/xcoff.c:371-377`); compare `./libbacktrace/libbacktrace/elf/elf.c:518-545`.
  - **Trigger and premises** — macOS, Windows or AIX, a program with symbols but without debug information.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — An error per frame instead of function names. The error is visible.
  - **Rating rationale** — Clear difference from the documentation; `backtrace_syminfo()` still works.
  - **Fix strategy** — Share the ELF fallback with the other readers, or limit the documentation to ELF.

- [x] **29.** `./libbacktrace/libbacktrace/elf/elf.c:6988` — Low · high · Runtime defect · callbacks & async I/O
  - **Symptom → cause** — The first `backtrace_syminfo()` call can run several callbacks. Problems with other modules go to the caller's error callback during initialization, and then the lookup goes on.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:192`: either callback is called exactly once.
  - **Feasible path** — `backtrace_syminfo()` → `fileline_initialize()` → `phdr_callback` passes the caller's callback to `backtrace_open()` and `elf_add()` (`./libbacktrace/libbacktrace/elf/elf.c:6979-6989`), ignores the failure → `./libbacktrace/libbacktrace/fileline.c:386` calls back again.
  - **Trigger and premises** — A loaded library that exists but cannot be read or is damaged.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A caller that relies on exactly one call may treat a success as an error or finish twice.
  - **Rating rationale** — First call only, with an unusual library.
  - **Fix strategy** — Collect module problems separately, or document that initialization can report additional errors.

- [x] **30.** `./libbacktrace/libbacktrace/elf/elf.c:6277` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — Some unusable files are rejected without any callback.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:162-164`: at least one call to either callback.
  - **Feasible path** — `backtrace_pcinfo()` → `elf_add()` with no section headers → `goto fail` at `./libbacktrace/libbacktrace/elf/elf.c:6276-6278` → 0. XCOFF: `./libbacktrace/libbacktrace/xcoff/xcoff.c:1115-1118` and `./libbacktrace/libbacktrace/xcoff/xcoff.c:1139-1141`.
  - **Trigger and premises** — A program without section headers that is not position-independent, or an XCOFF file with the wrong type or without a `.text` section.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The first call returns 0 with no explanation; later calls report only the general error.
  - **Rating rationale** — Unusual files; diagnosis is lost.
  - **Fix strategy** — Report a specific error at these exits.

- [x] **31.** `./libbacktrace/libbacktrace/macho/macho.c:1200` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — Symbols of a Mach-O image are lost if its debug file is damaged. The loop goes on before it looks at the flag for symbols.
  - **Violated contract or invariant** — The symbols have been added to the state's list by then; `./libbacktrace/libbacktrace/backtrace.h:192-195` requires their use.
  - **Feasible path** — `macho_add()` publishes the symbols, then the dSYM fails (`./libbacktrace/libbacktrace/macho/macho.c:1132-1136`) → `continue` at `./libbacktrace/libbacktrace/macho/macho.c:1198-1201` skips `./libbacktrace/libbacktrace/macho/macho.c:1206-1208` → `macho_nosyms` is installed.
  - **Trigger and premises** — macOS, a damaged dSYM with the right UUID, and no other image with symbols.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — `backtrace_syminfo()` reports no symbol table.
  - **Rating rationale** — Rare combination.
  - **Fix strategy** — Look at the flag for symbols also after a failure.

- [x] **32.** `./libbacktrace/libbacktrace/macho/macho.c:774` — Low · high · Runtime defect · robustness
  - **Symptom → cause** — A fat file whose entry points to offset 0 leads to endless recursion.
  - **Violated contract or invariant** — A damaged file must be rejected; the reader otherwise checks offsets and sizes.
  - **Feasible path** — `macho_add()` → `macho_add_fat()` (`./libbacktrace/libbacktrace/macho/macho.c:969-993`) → `macho_add()` with `foffset` 0 (`./libbacktrace/libbacktrace/macho/macho.c:774`) → the same fat header again.
  - **Trigger and premises** — A fat header with a matching CPU type and offset 0.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Stack overflow in the first lookup.
  - **Rating rationale** — Only with a damaged image that is nevertheless loaded, or a damaged dSYM.
  - **Fix strategy** — Do not accept a fat header inside a fat file.

- [x] **33.** `./libbacktrace/libbacktrace/macho/macho.c:376` — Low · high · Runtime defect · numerics
  - **Symptom → cause** — Section offsets beyond 4 GiB are cut to 32 bits.
  - **Violated contract or invariant** — The offset parameter and the sum are file offsets; 64-bit fat files allow larger values (`./libbacktrace/libbacktrace/macho/macho.c:747-757`).
  - **Feasible path** — `macho_add()` with a slice offset ≥ 4 GiB → `(uint32_t)(offset + section.offset)` at `./libbacktrace/libbacktrace/macho/macho.c:366` and `./libbacktrace/libbacktrace/macho/macho.c:376`.
  - **Trigger and premises** — A 64-bit fat file whose slice starts at or beyond 4 GiB.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong bytes are read as DWARF; normally an error follows.
  - **Rating rationale** — Very large files only.
  - **Fix strategy** — Keep the sum in the type of file offsets.

- [x] **34.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:737` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — On AIX the exact address of an instruction gets the line before. The search stops at an entry whose address equals the PC.
  - **Violated contract or invariant** — `./libbacktrace/libbacktrace/backtrace.h:157-158`: file and line for the given program counter.
  - **Feasible path** — `backtrace_pcinfo()` → `xcoff_lookup_pc`: an odd PC from the unwinder is rounded up (`./libbacktrace/libbacktrace/xcoff/xcoff.c:706-708`), and `pc <= address` ends the search (`./libbacktrace/libbacktrace/xcoff/xcoff.c:737`).
  - **Trigger and premises** — AIX, a file without DWARF, and an aligned PC at the start of a line, as a direct `backtrace_pcinfo()` call or a signal frame gives. The callback also receives the rounded PC.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Line number of the previous statement.
  - **Rating rationale** — Old debug format on one platform; normal return addresses are not affected.
  - **Fix strategy** — Distinguish return addresses from exact addresses before comparing.

- [x] **35.** `./libbacktrace/libbacktrace/xcoff/xcoff.c:1431` — Low · high · Runtime defect · robustness
  - **Symptom → cause** — A damaged AIX archive can cause an endless loop. The offsets of the members are followed without a limit.
  - **Violated contract or invariant** — A damaged file must be rejected; other chains in the library have limits (`./libbacktrace/libbacktrace/dwarf.c:705-713`).
  - **Feasible path** — `xcoff_armem_add()` → `ar_nxtmem` points to an earlier member (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1461-1467`).
  - **Trigger and premises** — AIX, an archive whose member chain is a circle and does not contain the wanted member.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The first lookup hangs.
  - **Rating rationale** — Damaged archive of a loaded library is unlikely.
  - **Fix strategy** — Require increasing offsets or limit the number of members.

- [x] **36.** `./libbacktrace/libbacktrace/elf/elf.c:7035` — Low · high · Runtime defect · undefined behavior
  - **Symptom → cause** — With FDPIC the variable `ret` is read without a value. It is only set in the branch for other targets.
  - **Violated contract or invariant** — C17 6.3.2.1p2: reading an uninitialized automatic object whose address is never taken is undefined.
  - **Feasible path** — `backtrace_initialize()` → the branch at `./libbacktrace/libbacktrace/elf/elf.c:7016-7026` is skipped → `ret < 0` at `./libbacktrace/libbacktrace/elf/elf.c:7035`.
  - **Trigger and premises** — A 32-bit FDPIC target, for which `./libbacktrace/libbacktrace/private/internal.h:279` switches the special case on.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — In practice the program file may be closed or left out at random, so its symbols are missing.
  - **Rating rationale** — Rare target that CI does not build, but every start there is affected.
  - **Fix strategy** — Treat FDPIC explicitly like a program whose address is not yet known.

- [x] **37.** `./libbacktrace/libbacktrace/elf/elf.c:646` — Low · medium · Runtime defect · resources
  - **Symptom → cause** — A symbol table without functions or variables can make a module fail. A request for 0 bytes becomes `mmap()` with length 0, which is an error.
  - **Violated contract or invariant** — The table is valid; POSIX `mmap()` fails with EINVAL for length 0.
  - **Feasible path** — `elf_initialize_syminfo` asks for 0 bytes (`./libbacktrace/libbacktrace/elf/elf.c:645-650`) → `backtrace_alloc` finds nothing in its list or does not get the lock (`./libbacktrace/libbacktrace/mmap.c:100-104`) → `./libbacktrace/libbacktrace/mmap.c:136-139`.
  - **Trigger and premises** — The allocator with `mmap()`, a module without suitable symbols, and an empty free list or another thread that holds the lock.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — An error is reported and the module is not used.
  - **Rating rationale** — Needs an unusual module and timing.
  - **Fix strategy** — Treat the empty table as a normal case before allocating.

- [x] **38.** `./libbacktrace/libbacktrace/elf/elf.c:6050` — Low · high · Runtime defect · resources
  - **Symptom → cause** — The work memory of the LZMA decoder is never released, not even on success.
  - **Violated contract or invariant** — Work memory belongs to the function; the comment about memory that is kept refers only to the result (`./libbacktrace/libbacktrace/elf/elf.c:6039-6040`).
  - **Feasible path** — `elf_uncompress_lzma` allocates at `./libbacktrace/libbacktrace/elf/elf.c:6050` and returns at lines 6062, 6070, 6077 and 6080 without releasing.
  - **Trigger and premises** — Every module with `.gnu_debugdata`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — About 28 KiB per module, once per state.
  - **Rating rationale** — Bounded, but in normal operation.
  - **Fix strategy** — Release the table on all exits.

- [x] **39.** `./libbacktrace/libbacktrace/elf/elf.c:4811` — Low · high · Runtime defect · resources
  - **Symptom → cause** — Several exits of the ELF reader leave memory or mappings behind.
  - **Violated contract or invariant** — The cleanup at `./libbacktrace/libbacktrace/elf/elf.c:4894-4897` and `./libbacktrace/libbacktrace/elf/elf.c:6890-6928` shows what each exit has to release.
  - **Feasible path** — Failed `.zdebug` decompression keeps the buffer (`./libbacktrace/libbacktrace/elf/elf.c:4809-4812`). The exits after a separate debug file do not release the view of `.gnu_debugdata` (`./libbacktrace/libbacktrace/elf/elf.c:6585`, `./libbacktrace/libbacktrace/elf/elf.c:6614`). A failed inner file keeps the unpacked data (`./libbacktrace/libbacktrace/elf/elf.c:6662-6669`). A failed allocation for a link name keeps `new_buf` (`./libbacktrace/libbacktrace/elf/elf.c:988-990`).
  - **Trigger and premises** — Damaged compressed sections; a program with both `.gnu_debugdata` and a debug file; lack of memory.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Memory up to the size of the section, once per module and state.
  - **Rating rationale** — Bounded, mostly on error paths.
  - **Fix strategy** — Use the common cleanup for these exits.

- [x] **40.** `./libbacktrace/libbacktrace/macho/macho.c:490` — Low · high · Runtime defect · resources
  - **Symptom → cause** — The Mach-O and XCOFF readers have the same kind of leaks.
  - **Violated contract or invariant** — Each function has a cleanup part that these exits bypass or that misses data.
  - **Feasible path** — Mach-O: return without releasing `sym_view` (`./libbacktrace/libbacktrace/macho/macho.c:488-491`); `arch_view_valid` is never set, so the view stays when no architecture matches (`./libbacktrace/libbacktrace/macho/macho.c:713`, `./libbacktrace/libbacktrace/macho/macho.c:783`); a release with a size that is 1 too small (`./libbacktrace/libbacktrace/macho/macho.c:888` against 829). XCOFF: copied names are never freed (`./libbacktrace/libbacktrace/xcoff/xcoff.c:534`), the line data stays when its reader fails (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1327-1332`), and `realloc()` overwrites the only pointer (`./libbacktrace/libbacktrace/xcoff/xcoff.c:1495`).
  - **Trigger and premises** — Read errors, damaged files, a fat file without the right architecture, or lack of memory.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Small to moderate leaks, once per module and state.
  - **Rating rationale** — Bounded and mostly on error paths.
  - **Fix strategy** — Set the flags after each acquisition and leave through the common cleanup.

- [x] **41.** `./libbacktrace/libbacktrace/elf/elf.c:6762` — Low · high · Runtime defect · resources
  - **Symptom → cause** — After a failed `close()` the same descriptor is closed again.
  - **Violated contract or invariant** — On Linux the descriptor is released even if `close()` reports an error, so a second call can hit another file.
  - **Feasible path** — `backtrace_close()` fails at `./libbacktrace/libbacktrace/elf/elf.c:6712` or `./libbacktrace/libbacktrace/elf/elf.c:6762` → `fail` → `./libbacktrace/libbacktrace/elf/elf.c:6926-6928`. Also `./libbacktrace/libbacktrace/pecoff/pecoff.c:842`, `./libbacktrace/libbacktrace/pecoff/pecoff.c:857`, `./libbacktrace/libbacktrace/macho/macho.c:1101` and `./libbacktrace/libbacktrace/xcoff/xcoff.c:1343`.
  - **Trigger and premises** — `close()` reports an error (EINTR, EIO), and in between another thread opens a file with the same number.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A file of the calling program could be closed.
  - **Rating rationale** — Errors of `close()` on files opened for reading are very rare.
  - **Fix strategy** — Mark the descriptor as closed before looking at the result.

- [x] **42.** `./libbacktrace/libbacktrace/elf/elf.c:1075` — Low · high · Runtime defect · robustness
  - **Symptom → cause** — A debug file with a wrong checksum ends the search. The remaining directories are not tried.
  - **Violated contract or invariant** — The function searches three places in order (`./libbacktrace/libbacktrace/elf/elf.c:1010-1047`); a file that does not match is not the wanted one.
  - **Feasible path** — `elf_open_debugfile_by_debuglink` takes the first file that can be opened, checks it at `./libbacktrace/libbacktrace/elf/elf.c:1071-1078` and gives up.
  - **Trigger and premises** — An outdated debug file beside the program and the right one in `.debug` or `/usr/lib/debug`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Line information is missing although it is installed.
  - **Rating rationale** — Uncommon installation; the fallback to symbols works.
  - **Fix strategy** — Check the checksum for each candidate and go on searching.

- [x] **43.** `./libbacktrace/libbacktrace/elf/elf.c:6662` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — `.gnu_debugdata` replaces the file's own debug sections, even if it is empty. An empty xz stream also leads to an access to descriptor -1.
  - **Violated contract or invariant** — The section is documented as a supplement with symbols; the helper treats a NULL buffer as a request to read from the descriptor.
  - **Feasible path** — `elf_uncompress_lzma` reports success with NULL (`./libbacktrace/libbacktrace/elf/elf.c:5997-6001`) → `elf_add(…, -1, NULL, …)` (`./libbacktrace/libbacktrace/elf/elf.c:6662`) fails → its result is returned (`./libbacktrace/libbacktrace/elf/elf.c:6669`), so the file's `.debug_*` sections are not read.
  - **Trigger and premises** — A file with an empty `.gnu_debugdata`, or one that has this section and its own `.debug_*` sections.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Misleading error or missing line information.
  - **Rating rationale** — Unusual files.
  - **Fix strategy** — Treat the empty result as absent and go on with the file's own sections.

- [x] **44.** `./libbacktrace/libbacktrace/elf/elf.c:6632` — Low · high · Runtime defect · robustness
  - **Symptom → cause** — A common debug file that refers to itself leads to endless recursion.
  - **Violated contract or invariant** — Other chains in the library have limits (`./libbacktrace/libbacktrace/dwarf.c:705-713`).
  - **Feasible path** — `elf_add()` → `.gnu_debugaltlink` → `elf_add()` for that file (`./libbacktrace/libbacktrace/elf/elf.c:6624-6635`) → the same reference again.
  - **Trigger and premises** — A damaged or badly made file whose reference leads to itself with the matching build ID.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The recursion ends with an error or a stack overflow, depending on the descriptor limit.
  - **Rating rationale** — Does not occur with files made by dwz.
  - **Fix strategy** — Ignore the reference in a file that was itself opened through one.

- [x] **45.** `./libbacktrace/libbacktrace/elf/elf.c:5525` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — Valid LZMA data with `lc=0` and `lp` of at least 1 is rejected. The loop that splits the parameter byte stops one step too early.
  - **Violated contract or invariant** — Format rule: parameter = (pb · 5 + lp) · 9 + lc with lc from 0 to 8. The loop above it uses `>=` (`./libbacktrace/libbacktrace/elf/elf.c:5520`).
  - **Feasible path** — `elf_uncompress_lzma_block` → remainder 9, 18, 27 or 36 → `lc` becomes 9 (`./libbacktrace/libbacktrace/elf/elf.c:5525-5529`) → rejected at `./libbacktrace/libbacktrace/elf/elf.c:5530`.
  - **Trigger and premises** — `.gnu_debugdata` made with `xz --lzma2=lc=0,lp=2` or similar.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The section is ignored and its symbols are missing.
  - **Rating rationale** — The default parameters are not affected. All 45 remainders were checked by hand.
  - **Fix strategy** — Use the same comparison as in the loop above.

- [x] **46.** `./libbacktrace/libbacktrace/elf/elf.c:2704` — Low · medium · Runtime defect · correctness
  - **Symptom → cause** — A valid zstd block can be rejected at the very end of a section. The table reader wants 15 bits before each entry, even if fewer are needed and left.
  - **Violated contract or invariant** — RFC 8878 section 4.1.1: an entry can be as short as 2 bits, and nothing has to follow.
  - **Feasible path** — `elf_zstd_read_fse` → `elf_fetch_bits` with fewer than 4 bytes left (`./libbacktrace/libbacktrace/elf/elf.c:1110-1122`) → failure.
  - **Trigger and premises** — Last block without a checksum, two tables of the one-value kind, and a short table and bit stream; a hand calculation gives 32 bits in total with 13 left at the critical read.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The whole section is dropped, without line information or an error.
  - **Rating rationale** — Confidence is medium because no real encoder output was checked.
  - **Fix strategy** — Fail only when an entry really needs more bits than are left.

- [x] **47.** `./libbacktrace/libbacktrace/elf/elf.c:5743` — Low · medium · Runtime defect · correctness
  - **Symptom → cause** — After a dictionary reset inside a block, LZMA data is decoded wrongly. The previous byte is taken from before the reset instead of being 0.
  - **Violated contract or invariant** — LZMA2 starts with an empty history after a reset. The code follows this for distances and positions (`./libbacktrace/libbacktrace/elf/elf.c:5704`, `./libbacktrace/libbacktrace/elf/elf.c:5749`), but not here.
  - **Feasible path** — Second chunk with a dictionary reset (`./libbacktrace/libbacktrace/elf/elf.c:5427-5430`) → first literal uses the wrong context (`./libbacktrace/libbacktrace/elf/elf.c:5743-5748`) → later literals differ.
  - **Trigger and premises** — One xz block with several dictionary resets. The `xz` tool does not normally write this.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Damaged symbols. A CRC32 check notices it; CRC64 and SHA-256 are not verified.
  - **Rating rationale** — Unusual encoder needed; confidence is medium for that reason.
  - **Fix strategy** — Decide by the start of the dictionary, not by the start of the output.

- [x] **48.** `./libbacktrace/libbacktrace/elf/elf.c:2404` — Low · high · Runtime defect · numerics
  - **Symptom → cause** — zlib sections of more than 4 GiB are rejected. Pointer differences are cut to 32 bits before the comparison.
  - **Violated contract or invariant** — The size is a 64-bit value in the ELF header, and RFC 1951 sets no limit.
  - **Feasible path** — `elf_zlib_inflate` → `./libbacktrace/libbacktrace/elf/elf.c:2404`, `./libbacktrace/libbacktrace/elf/elf.c:2409`, also `./libbacktrace/libbacktrace/elf/elf.c:1888-1889` and `./libbacktrace/libbacktrace/elf/elf.c:2369`.
  - **Trigger and premises** — 64-bit system and an uncompressed section larger than 4 GiB.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The section is dropped. Cutting only makes the value smaller, so no access is out of bounds.
  - **Rating rationale** — Very large sections only.
  - **Fix strategy** — Compare in the width of `size_t`.

- [x] **49.** `./libbacktrace/libbacktrace/elf/elf.c:6024` — Low · medium · Runtime defect · undefined behavior
  - **Symptom → cause** — Up to one byte is read behind the compressed data of a damaged xz file.
  - **Violated contract or invariant** — Reads must stay inside `compressed_size`; the comparison with the footer comes only afterwards (`./libbacktrace/libbacktrace/elf/elf.c:6034`).
  - **Feasible path** — `elf_uncompress_lzma` → two variable-length numbers → rounding up (`./libbacktrace/libbacktrace/elf/elf.c:6019`) → `./libbacktrace/libbacktrace/elf/elf.c:6024-6026`.
  - **Trigger and premises** — A damaged stream of 31 bytes whose numbers run into the footer; derived by hand.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Undefined behavior; in practice the byte is normally in the mapped page.
  - **Rating rationale** — Damaged input only. Confidence is medium for the exact example, high for the missing check.
  - **Fix strategy** — Check the end before reading the checksum.

- [x] **50.** `./libbacktrace/libbacktrace/elf/elf.c:1793` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — Several zlib streams in one section cannot be read, although the loop is meant for them.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/elf/elf.c:1787-1789`: keep going as long as there is something to read.
  - **Feasible path** — After the last block of a stream the checksum is not skipped, and the final check compares the last checksum with the whole output (`./libbacktrace/libbacktrace/elf/elf.c:2572`).
  - **Trigger and premises** — A section with concatenated streams.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The section is dropped.
  - **Rating rationale** — No current linker is known to write this.
  - **Fix strategy** — Finish and check each stream separately, or remove the claim.

- [x] **51.** `./libbacktrace/libbacktrace/elf/elf.c:5809` — Low · high · Runtime defect · robustness
  - **Symptom → cause** — Some damaged LZMA data is accepted. The amount of output is not compared with the announced size, and the first chunk may come without the required reset.
  - **Violated contract or invariant** — The caller treats `*uncompressed_size` bytes as valid (`./libbacktrace/libbacktrace/elf/elf.c:6046-6047`).
  - **Feasible path** — `elf_uncompress_lzma_block` returns success at `./libbacktrace/libbacktrace/elf/elf.c:5865` with less output than announced; a first chunk with 0x80 to 0x9f uses `probs` uninitialized (`./libbacktrace/libbacktrace/elf/elf.c:5536-5548`).
  - **Trigger and premises** — Damaged data with matching container checksums.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The ELF reader gets partly uninitialized contents and rejects them or shows wrong symbols.
  - **Rating rationale** — Damaged input only; indexes stay in range.
  - **Fix strategy** — Require the reset in the first chunk and compare the sizes at the end.

- [x] **52.** `./libbacktrace/libbacktrace/dwarf.c:3764` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — The declaration line can be missing for inlined C++ functions. The reader returns as soon as it has the linkage name and does not read later attributes.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/dwarf.c:3678-3682`: the line is set if available. DWARF does not fix the order of attributes.
  - **Feasible path** — `read_function_entry` → `read_referenced_name` → return at `./libbacktrace/libbacktrace/dwarf.c:3764-3766`. A function with a linkage name of its own does not read its origin at all (`./libbacktrace/libbacktrace/dwarf.c:3969-3971`).
  - **Trigger and premises** — MOREDATA and an entry in which `DW_AT_linkage_name` stands before `DW_AT_decl_line`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — `backtrace_decl_lineno` is 0.
  - **Rating rationale** — Only the additional field, and 0 means not available.
  - **Fix strategy** — Read the rest of the entry before returning the name.

- [x] **53.** `./libbacktrace/libbacktrace/dwarf.c:2792` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — A unit without a line table gets the table of another unit. A missing `DW_AT_stmt_list` is stored as offset 0, which is a valid offset.
  - **Violated contract or invariant** — The attribute is optional (DWARF 5 section 3.1.1).
  - **Feasible path** — `./libbacktrace/libbacktrace/dwarf.c:2792` → first lookup → `read_line_info` reads at offset 0 (`./libbacktrace/libbacktrace/dwarf.c:3540-3549`) → `line_search` accepts the last entry for higher addresses.
  - **Trigger and premises** — A unit with an address range but without the attribute.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — File and line of a foreign unit.
  - **Rating rationale** — No common compiler is known to write such units.
  - **Fix strategy** — Remember whether the attribute was present.

- [x] **54.** `./libbacktrace/libbacktrace/dwarf.c:4429` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — The first lookup in a unit without usable lines gives less than the second. The retry for a better unit can never run, because its condition is only set on success.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/dwarf.c:4426-4428`: try again to see if there is a better unit.
  - **Feasible path** — `read_line_info` fails → `lines` is -1 and `new_data` stays 0 (`./libbacktrace/libbacktrace/dwarf.c:4385-4400`) → `./libbacktrace/libbacktrace/dwarf.c:4429` is false → callback without data. The next call skips the unit in the loop at `./libbacktrace/libbacktrace/dwarf.c:4353-4367`.
  - **Trigger and premises** — A unit with an empty or damaged line table whose range lies inside that of another unit.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — No file, line or name on the first call; the right ones later.
  - **Rating rationale** — Overlapping units are unusual.
  - **Fix strategy** — Set the marker after each attempt, not only after a success.

- [x] **55.** `./libbacktrace/libbacktrace/dwarf.c:3366` — Low · high · Runtime defect · error handling
  - **Symptom → cause** — An incomplete line table is kept if memory runs out while reading it. The result of `add_line` is ignored.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/dwarf.c:2853-2854`: 1 on success, 0 on failure.
  - **Feasible path** — `read_line_program` → `add_line` fails at `./libbacktrace/libbacktrace/dwarf.c:3366` or `./libbacktrace/libbacktrace/dwarf.c:3450` → reading goes on → success at `./libbacktrace/libbacktrace/dwarf.c:3602` → the table is stored for good.
  - **Trigger and premises** — A failing allocation while the table grows.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong lines for this unit later, and possibly one error callback per row.
  - **Rating rationale** — Lack of memory only.
  - **Fix strategy** — Stop reading at the first failure.

- [x] **56.** `./libbacktrace/libbacktrace/dwarf.c:4415` — Low · medium · Runtime defect · concurrency
  - **Symptom → cause** — Two threads that read the same unit can leave a mixture of their results. The code assumes that both read the same, which is not true if an allocation failed in one of them.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/dwarf.c:4402-4407`; the four fields belong together.
  - **Feasible path** — Four separate stores at `./libbacktrace/libbacktrace/dwarf.c:4415-4419` → a reader combines the count of one thread with the array of the other (`./libbacktrace/libbacktrace/dwarf.c:4438`, `./libbacktrace/libbacktrace/dwarf.c:4481-4488`).
  - **Trigger and premises** — THREADED, overlapping first lookup in a unit, and a failed allocation in one thread.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — NULL access or a read behind an array.
  - **Rating rationale** — Two rare conditions together.
  - **Fix strategy** — Publish one pointer to a complete record.

- [x] **57.** `./libbacktrace/libbacktrace/dwarf.c:4142` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — Functions of a damaged unit end up in the table of the next one. The shared vector is not emptied after a failure.
  - **Violated contract or invariant** — The table must hold the functions of one unit; on success the counter is reset (`./libbacktrace/libbacktrace/dwarf.c:4177`).
  - **Feasible path** — Without THREADED `ddata->fvec` is used (`./libbacktrace/libbacktrace/dwarf.c:4394`) → `read_function_entry` fails → return at `./libbacktrace/libbacktrace/dwarf.c:4142`.
  - **Trigger and premises** — Flags without THREADED and a unit whose functions cannot be read completely.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Missing or wrong function names in the undamaged unit.
  - **Rating rationale** — Damaged data only.
  - **Fix strategy** — Reset the vector on the failure path too.

- [x] **58.** `./libbacktrace/libbacktrace/dwarf.c:2622` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — Range lists can be read with a wrong base address. An index into the address table is used as if it were the address, and functions use their own value instead of that of the unit.
  - **Violated contract or invariant** — DWARF 5 section 2.17.3: the base is the unit's `DW_AT_low_pc`. The second reader does it right (`./libbacktrace/libbacktrace/dwarf.c:3916-3930`).
  - **Feasible path** — `find_address_ranges` → `add_ranges(…, pcrange.lowpc, …)` at `./libbacktrace/libbacktrace/dwarf.c:2621-2623`.
  - **Trigger and premises** — A unit with an indexed `DW_AT_low_pc` and offset pairs without a base entry, or a function with ranges in a unit that has only `DW_AT_low_pc`.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The unit is not found for its addresses.
  - **Rating rationale** — No common compiler is known to write this form.
  - **Fix strategy** — Determine the base in one common function for both readers.

- [x] **59.** `./libbacktrace/libbacktrace/dwarf.c:3387` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — `DW_LNE_define_file` selects a file instead of adding it to the table.
  - **Violated contract or invariant** — DWARF 4 section 6.2.5.3: the operation adds an entry to the file list.
  - **Feasible path** — `read_line_program` `./libbacktrace/libbacktrace/dwarf.c:3387-3437` → a later `DW_LNS_set_file` with the new number → error at `./libbacktrace/libbacktrace/dwarf.c:3470-3475`.
  - **Trigger and premises** — Line programs of old producers that use this operation.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The unit loses its line information.
  - **Rating rationale** — Obsolete since DWARF 5.
  - **Fix strategy** — Add the entry to the list, or reject the operation with a clear message.

- [x] **60.** `./libbacktrace/libbacktrace/dwarf.c:2866` — Low · high · Runtime defect · performance
  - **Symptom → cause** — Duplicate line entries are not removed in position-independent files. The new address is compared with a stored one that already contains the base address.
  - **Violated contract or invariant** — Comment at `./libbacktrace/libbacktrace/dwarf.c:2862-2863`: the same mapping is ignored.
  - **Feasible path** — `add_line` compares the raw `pc` (`./libbacktrace/libbacktrace/dwarf.c:2866`), but stores the sum (`./libbacktrace/libbacktrace/dwarf.c:2885`).
  - **Trigger and premises** — Any PIE or shared library with repeated rows, such as those from discriminators.
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — More memory; the results are right.
  - **Rating rationale** — Normal operation, small effect.
  - **Fix strategy** — Compare in the same address space.

- [x] **61.** `./libbacktrace/libbacktrace/unknown/unknown.test.c:29` — Low · high · Test defect · test quality
  - **Symptom → cause** — The test of the reader for unknown formats checks a field that is never set. `check_symbol` looks at `has_name`, which only the symbol callback sets.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/unknown/unknown.test.c:14-16`: one call without a function name and without an error.
  - **Misleading case** — The reader invents a file, a line and a function; `lookup_on_frame` stores them (`./libbacktrace/libbacktrace/testing/object_file.c:83-98`), but the check looks only at the count and at `has_name`, and passes.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Wrong output on unknown systems would not be noticed.
  - **Rating rationale** — Small reader with little logic.
  - **Fix strategy** — Check the stored frame instead.

- [x] **62.** `./libbacktrace/libbacktrace/testing/object_file.c:266` — Low · high · Test defect · test quality
  - **Symptom → cause** — The test for failing allocations accepts the allocator's own message as proof. It does not see whether the caller handled the failure.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/testing/object_file.c:274`: failing allocations are reported.
  - **Misleading case** — `add_line` ignores the failure and a wrong table is stored, but `./libbacktrace/libbacktrace/alloc.c` has already reported an error, so the count is not 0. The failure also stays active (`./libbacktrace/libbacktrace/testing/instrumented_alloc.c:70`), so a single failure with further work is not tested here. For lookups that report an error anyway, the check cannot fail.
  - **Linked finding** — 55
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Finding 55 passes.
  - **Rating rationale** — Inherits the severity of the error it lets pass; the loops do find crashes.
  - **Fix strategy** — Compare the result with the expected one, and let only one allocation fail.

- [x] **63.** `./libbacktrace/tools/run_alloc_test.sh:61` — Low · high · Test defect · test quality
  - **Symptom → cause** — Most allocations are never made to fail. After ten passes in a row the step grows tenfold each time.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/alloc.test.c:74-76`: the script makes each of them fail.
  - **Misleading case** — An error at an allocation that the steps of 10, 100 or 1000 jump over is not found. The script's own comment explains the sampling (`./libbacktrace/tools/run_alloc_test.sh:54-57`), the test's description does not.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The test promises more than it does.
  - **Rating rationale** — Deliberate limit for the running time, wrong only in the description.
  - **Fix strategy** — Correct the description or vary the starting point.

- [x] **64.** `./libbacktrace/tools/process_test_binary.sh:43` — Low · high · Test defect · test quality
  - **Symptom → cause** — The dwz tests can pass without dwz. If the tool fails, the unprocessed program is tested.
  - **Safeguarded behavior** — `./libbacktrace/tools/process_test_binary.sh:33-35`: the common part is moved to a file of its own.
  - **Misleading case** — dwz rejects the input, the script copies the original (`./libbacktrace/tools/process_test_binary.sh:42-45`), and the test with ordinary debug information passes. Nothing checks for `.gnu_debugaltlink`.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The reader for common debug files would be untested without notice.
  - **Rating rationale** — The existing CI logs show no such message; `./libbacktrace/libbacktrace/elf/elf.test.c` tests the reader with generated files too.
  - **Fix strategy** — Mark the test as skipped in this case.

- [x] **65.** `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:275` — Low · high · Test defect · test quality
  - **Symptom → cause** — Missing tools remove tests without a message. A failed check for the unwinder even empties the main tests, which then pass.
  - **Safeguarded behavior** — The suite is meant to cover separate, compressed and processed debug information.
  - **Misleading case** — Without `dwz`, `xz`, `nm` or `objcopy` the tests are not registered (`./libbacktrace/cmake/libbacktrace-unit-tests.cmake:229-311`). If `BACKTRACE_SUPPORTED` becomes 0, `./libbacktrace/libbacktrace/backtrace.test.c` and `./libbacktrace/tests/basics/driver.c:61-83` do nothing and succeed.
  - **Linked finding** — none established
  - **Evidence status** — Static argument, supported by existing CI logs: 57 tests in the jobs that install dwz, 53 in the job `asan`.
  - **Impact** — A green run does not show which formats were tested. The job with AddressSanitizer never sees dwz files.
  - **Rating rationale** — Visible only in the number of tests.
  - **Fix strategy** — Print what is missing, and require the full set in CI.

- [x] **66.** `./libbacktrace/libbacktrace/elf/elf_zstd.fuzz.c:30` — Low · high · Test defect · test quality
  - **Symptom → cause** — The zstd fuzz target cannot see a write one byte behind the output. It allocates one byte more than it tells the decoder.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/elf/elf_zstd.fuzz.c:23`: reads and writes stay inside the buffers.
  - **Misleading case** — The decoder writes to `output[output_size]`; the byte belongs to the allocation, so AddressSanitizer reports nothing.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — The most typical boundary error would stay hidden in the nightly run.
  - **Rating rationale** — The unit test uses the exact size for fixed samples.
  - **Fix strategy** — Allocate the exact size and treat 0 separately.

- [x] **67.** `./libbacktrace/libbacktrace/state.test.c:47` — Low · high · Test defect · test quality
  - **Symptom → cause** — The second call on an unreadable file is hardly checked. The test only requires that no symbol callback ran.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/state.test.c:28-29`: later lookups do nothing; the header promises exactly one callback (`./libbacktrace/libbacktrace/backtrace.h:192`).
  - **Misleading case** — The library reports nothing at all on the second call, against its contract, and the test passes. The comment contradicts the actual message at `./libbacktrace/libbacktrace/fileline.c:233`.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A lost error message would not be noticed.
  - **Rating rationale** — Small gap on an error path.
  - **Fix strategy** — Require exactly one error with the expected text.

- [x] **68.** `./libbacktrace/libbacktrace/moredata.test.c:186` — Low · high · Test defect · test quality
  - **Symptom → cause** — Some tests read frames without checking how many there are. The arrays are uninitialized before.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/moredata.test.c:260-261` and the corresponding tests in `./libbacktrace/libbacktrace/backtrace.test.c`: the right frames are reported.
  - **Misleading case** — The library delivers too few frames without an error; the test reads uninitialized pointers and crashes or prints a misleading message. `test1` in the same file does check the count (`./libbacktrace/libbacktrace/moredata.test.c:120`).
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A failure is harder to understand; an undetected one is unlikely.
  - **Rating rationale** — The test normally still fails.
  - **Fix strategy** — Check the count first, as `test1` does.

- [x] **69.** `./libbacktrace/libbacktrace/print.test.c:119` — Low · high · Test defect · test quality
  - **Symptom → cause** — The test does not look at the error output it describes. It only checks that the file stays empty.
  - **Safeguarded behavior** — `./libbacktrace/libbacktrace/print.test.c:82`: an error goes to the standard error output and not into the file.
  - **Misleading case** — The message is lost completely, and the test passes.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — A missing error message would not be noticed.
  - **Rating rationale** — Small gap in the user-visible output.
  - **Fix strategy** — Redirect the error output and check the text.

- [x] **70.** `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:234` — Low · high · Test defect · test quality
  - **Symptom → cause** — The expected failure for PE debug links accepts any reason.
  - **Safeguarded behavior** — `./libbacktrace/cmake/libbacktrace-unit-tests.cmake:233`: the feature is not implemented.
  - **Misleading case** — The test program fails for another reason, and the test still counts as passed.
  - **Linked finding** — none established
  - **Evidence status** — Static argument from the source; not executed.
  - **Impact** — Another fault on Windows could hide behind the known one.
  - **Rating rationale** — The same program is tested without processing.
  - **Fix strategy** — Check for the specific message.

- [x] **71.** `./libbacktrace/libbacktrace/sort.test.c:42` — Low · medium · Coverage gap · test quality
  - **Symptom → cause** — The fallback of the sort function is hardly tested.
  - **Risk path** — Heapsort when the partitions are uneven, `./libbacktrace/libbacktrace/sort.c:69-77`, used for all symbol and line tables.
  - **Search scope** — `./libbacktrace/libbacktrace/sort.test.c` and all callers in tests, by reading and by tracing the inputs by hand.
  - **Result** — Unverified: choosing the larger child and moving elements down. The input at `./libbacktrace/libbacktrace/sort.test.c:42` reaches the fallback with only two elements.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — An error there would give wrong names for unfavorable tables only.
  - **Rating rationale** — The code was read and no error was found.
  - **Fix strategy** — Add larger inputs that exhaust the depth limit, with elements of 8 and more bytes.

- [ ] **72.** `./libbacktrace/libbacktrace/elf/elf.c:5525` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Several valid forms of compressed data have no sample.
  - **Risk path** — LZMA parameters other than the defaults, dictionary resets, the end marker; zstd blocks that repeat tables or literals; findings 14, 45, 46 and 47.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `lc`, `lp`, `treeless`, `repeat`, `RLE`; names of the samples in the three decompressor tests.
  - **Result** — No test found within the searched scope for these forms. Default forms, truncation and changed bytes are covered (`./libbacktrace/libbacktrace/elf/elf_lzma.test.c:180`, `./libbacktrace/libbacktrace/elf/elf_zstd.test.c:314`).
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Four findings are not detected.
  - **Rating rationale** — Unusual forms with limited effect.
  - **Fix strategy** — Add small samples for each form.

- [x] **73.** `./libbacktrace/libbacktrace/dwarf.c:2726` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — DWARF type units and discarded line sequences are untested.
  - **Risk path** — Offsets after type units (`./libbacktrace/libbacktrace/dwarf.c:2726-2729`) and line sequences at address 0 (`./libbacktrace/libbacktrace/dwarf.c:3385`); findings 12 and 13.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `DW_UT`, `unit_type`, `gc-sections`, `COMDAT`.
  - **Result** — No test found within the searched scope. The generated units are all of the type for compile units (`./libbacktrace/libbacktrace/testing/dwarf_unit.c:356`).
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Two findings are not detected.
  - **Rating rationale** — Special compiler and linker options.
  - **Fix strategy** — Extend the generator by a type unit and a sequence at address 0.

- [x] **74.** `./libbacktrace/libbacktrace/read.c:47` — Low · high · Coverage gap · test quality
  - **Symptom → cause** — Short reads, a very large and a negative number of skipped frames, and a failure inside the `mmap()` allocator are untested.
  - **Risk path** — `./libbacktrace/libbacktrace/read.c:45-57`, `./libbacktrace/libbacktrace/backtrace.c:103-120`, `./libbacktrace/libbacktrace/backtrace.c:158`, `./libbacktrace/libbacktrace/mmap.c:132-145`; findings 16, 25, 26 and 37.
  - **Search scope** — All `*.test.c` and `*.fuzz.c` under `./libbacktrace/libbacktrace/`, `./libbacktrace/libbacktrace/testing/`, `./libbacktrace/tests/`, `./libbacktrace/tools/`, `./libbacktrace/fuzz/regression_main.c`, the CMake files of the package. Searched completely by reading, plus text search for `read(`, `short`, `INT_MAX`, calls of the public functions with their `skip` argument, `mmap`.
  - **Result** — No test found within the searched scope. The tests skip 0 to 2 frames, and only `./libbacktrace/libbacktrace/alloc.c` is instrumented.
  - **Evidence status** — Static search of the test code; not executed.
  - **Impact** — Four findings are not detected.
  - **Rating rationale** — Edge cases with simple tests.
  - **Fix strategy** — Add a replacement for `read()` that delivers in parts, and calls with extreme values.

- [x] **75.** `./libbacktrace/libbacktrace/dwarf.c:2621` — Low · high · Maintainability risk · maintainability
  - **Symptom → cause** — The base address for range lists is determined in two places in different ways.
  - **Locations** — `find_address_ranges` (`./libbacktrace/libbacktrace/dwarf.c:2621-2623`) and `read_function_entry` (`./libbacktrace/libbacktrace/dwarf.c:3916-3930`).
  - **Mechanism** — Only the second place resolves indexes and distinguishes unit and function. A change to one does not reach the other; finding 58 is the result.
  - **Evidence status** — Static comparison of both locations.
  - **Impact** — Units and functions can disagree about the same addresses.
  - **Rating rationale** — Evidenced by one actual difference.
  - **Fix strategy** — Move the rule into one function.

### ❔ Open questions

- [x] **76.** `./libbacktrace/libbacktrace/dwarf.c:3085` — Medium · Open question · correctness
  - **Missing premise** — Whether supported compilers write a unit in the 64-bit format together with a line table in the 32-bit format. The reader uses the unit's format for strings in the line table, not the table's own.
  - **Missing evidence** — The output of `gcc -gdwarf-5 -gdwarf64` on a supported system, shown with `readelf`, or a statement of the DWARF standard for this mixture (section 7.4).
  - **Potential impact if confirmed** — Offsets are read with 8 instead of 4 bytes, and the affected units lose files, lines and function names.

- [x] **77.** `./libbacktrace/libbacktrace/pecoff/pecoff.c:930` — Medium · Open question · lifetime & memory
  - **Missing premise** — Whether data of unloaded DLLs is meant to stay. The notification handles only loading.
  - **Missing evidence** — A project decision or a documented limit. The documentation covers only the unloading of the DLL that contains the library itself.
  - **Potential impact if confirmed** — Wrong names when another DLL gets the same address, and memory that grows with each load.

- [x] **78.** `./libbacktrace/libbacktrace/dwarf.c:4433` — Low · Open question · correctness
  - **Missing premise** — Whether a unit with missing line or function data should fall back to the symbol table. At present the name is NULL, also where the table has it.
  - **Missing evidence** — A statement for units with partial data; the documentation describes the fallback only for missing debug information.
  - **Potential impact if confirmed** — Avoidable gaps in backtraces through files with partial debug information.

- [x] **79.** `./libbacktrace/libbacktrace/elf/elf.c:6965` — Low · Open question · build & portability
  - **Missing premise** — Whether all supported C libraries report the main program first and without a name. The code relies on it to give a PIE its address.
  - **Missing evidence** — The behavior of `dl_iterate_phdr()` on musl and FreeBSD, and for a start through the dynamic loader.
  - **Potential impact if confirmed** — The program's file is closed unread, so its own frames have no names or lines.

- [x] **80.** `./libbacktrace/libbacktrace/macho/macho.c:1171` — Low · Open question · concurrency
  - **Missing premise** — Whether an image can be unloaded while the list is read. Name and address of an image are asked for in separate calls with the same index.
  - **Missing evidence** — The guarantees of the dyld interface for changes in between, or a rule that forbids unloading during the first call.
  - **Potential impact if confirmed** — An image gets the address of another one, which gives wrong names.

## 6. Systemic patterns

1. **State is published or marked before it is complete, or a failure in one part is applied to the whole**
   - **Representative locations** — `./libbacktrace/libbacktrace/pecoff/pecoff.c:812`, `./libbacktrace/libbacktrace/xcoff/xcoff.c:1225`, `./libbacktrace/libbacktrace/fileline.c:332`, `./libbacktrace/libbacktrace/dwarf.c:3366`
   - **Approximate count and method** — 7 confirmed cases, counted by finding
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 3, 6, 7, 8, 31, 55, 56

2. **Shared fields are changed with separate load and store steps, plain accesses or several independent stores**
   - **Representative locations** — `./libbacktrace/libbacktrace/fileline.c:362`, `./libbacktrace/libbacktrace/elf/elf.c:7059`, `./libbacktrace/libbacktrace/dwarf.c:4446`, `./libbacktrace/libbacktrace/dwarf.c:4415`
   - **Approximate count and method** — 5 confirmed cases, counted by finding; all uses of `threaded` and of the atomic helpers were read
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 6, 15, 17, 24, 56

3. **The four readers solve the same task in separate copies that have drifted apart: merging of modules, fallback to symbols, cleanup**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/elf.c:7003`, `./libbacktrace/libbacktrace/macho/macho.c:1156`, `./libbacktrace/libbacktrace/pecoff/pecoff.c:983`, `./libbacktrace/libbacktrace/xcoff/xcoff.c:1556`
   - **Approximate count and method** — 5 confirmed cases, counted by finding, from a comparison of the four `backtrace_initialize()` functions
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 7, 11, 24, 28, 31

4. **The promised number of callbacks is not kept: none, or several instead of one**
   - **Representative locations** — `./libbacktrace/libbacktrace/backtrace.c:176`, `./libbacktrace/libbacktrace/fileline.c:362`, `./libbacktrace/libbacktrace/elf/elf.c:6277`, `./libbacktrace/libbacktrace/elf/elf.c:6988`
   - **Approximate count and method** — 4 confirmed cases, counted by finding; all exits of the public functions were followed
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 6, 25, 29, 30

5. **Exits bypass the common cleanup, or cleanup runs twice**
   - **Representative locations** — `./libbacktrace/libbacktrace/elf/elf.c:4811`, `./libbacktrace/libbacktrace/elf/elf.c:6762`, `./libbacktrace/libbacktrace/macho/macho.c:490`, `./libbacktrace/libbacktrace/xcoff/xcoff.c:1495`
   - **Approximate count and method** — 4 findings with 18 individual places, counted by reading all `return` and `goto` exits of the four readers
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 38, 39, 40, 41

6. **Tests accept a weaker result than their description claims**
   - **Representative locations** — `./libbacktrace/tools/run_alloc_test.sh:48`, `./libbacktrace/libbacktrace/moredata.test.c:260`, `./libbacktrace/libbacktrace/testing/object_file.c:266`
   - **Approximate count and method** — all test defects except the one for frame counts; counted by comparing the description of each test with its checks
   - **Searched scope** — production code or, for the last pattern, test code as listed in section 4
   - **Linked findings** — 18, 19, 20, 61, 62, 63, 64, 65, 66, 67, 69, 70

