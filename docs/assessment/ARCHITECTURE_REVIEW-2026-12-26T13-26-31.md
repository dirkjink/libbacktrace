# Architecture & Appropriateness Analysis — libbacktrace

1. Identification of the Codebase
   - **Repository** — `https://github.com/dirkjink/libbacktrace.git`
   - **Commit (full object ID, SHA-1 object format)** — `1e40a6a60bbe8c5bf86264d66daf2c7e2d034d6f`
   - **Reference (branch/tag)** — `refs/heads/master`, equal to `origin/master`. No release tag exists.
   - **Working tree** — Clean before this report was written, including the rule files.
   - **Applied architectural rules** — At the analyzed commit: `./docs/decisions/0001-adopt-cmake-canonical.md` (accepted, 2026-12-24), `./CONVENTION.md`, `./docs/TOOLSET.md`, `./.github/scripts/check-layout.cmake`. External: the specification of `cmake-canonical` at `c60037fa84037d06335a7166c6f55c44f334fb11`, the revision that decision 0001 names. Review instructions: `architecture-review-c23.md`, SHA-256 `dea55cc8d5a317ed1458d7269ae0762d3dac031eb868e29619ecc6949ccfd127` (not under version control).
2. Scope of the Analysis
   - **Included** — The package `./libbacktrace/` with its library target `libbacktrace`, its test targets and CMake files; the workspace files in `./`; `./.github/` and `./docs/` as evidence for contracts and tooling cost.
   - **Excluded** — Contents of the fuzz corpora, of `./libbacktrace/tests/data/` and of the individual trees in `./.github/layout-fixtures/`. Generated headers (`config.h`, `backtrace_supported.h`, `export.h`, `version.h`) were read as templates and as generated in one Linux build. They select backends and determine the public support macros; their values on Windows, macOS, AIX and the BSDs are a blind spot.
   - **Test code** — Subject of the analysis, parts A and B. Build structure, library variants and substitution mechanisms were reviewed; individual assertions were not.
3. Analysis Environment & Tools
   - **Target environment** — Hosted x86_64-linux-gnu, GCC 13.3.0, `-std=c17` without extensions (not C23, rule CODE-1), glibc 2.39, GNU ld 2.42. Definitions `_GNU_SOURCE` and `LIBBACKTRACE_STATIC_DEFINE`, `-fvisibility=hidden`, `-funwind-tables`, `-O3 -DNDEBUG`. No forced includes. Source: `compile_commands.json` of an existing Release build of the same source content with the preset `ci` (external artifact `b-ci`, not archived). An existing MinGW cross build was consulted for its generated headers only.
   - **Supported toolchain matrix** — `./docs/TOOLSET.md:23-27,55-60`: GCC 13 to 16, Clang 18, 20 and 23, Apple Clang 17; Ubuntu 24.04 (x86-64, i386, arm64), Alpine/musl (x86-64, i386), Windows UCRT64 and CLANGARM64, macOS arm64 ("not proven yet"). MSVC is rejected by `./libbacktrace/libbacktrace/private/platform_config.h`. The lowest C dialect promised to consumers: `[MISSING - please supply]`, see question 13.
   - **Distribution and compatibility** — Source, static archive or shared library, with a CMake package `backtrace::backtrace`; no pkg-config file. Version 1.0.0, not released yet. `./libbacktrace/CMakeLists.txt:38-47` states that only a new major version may break API and ABI. Known deployed consumers: `[MISSING - please supply]`; none found in the repository.
   - **Build system** — CMake 4.5.1 and Ninja 1.11.1 in the build examined; minimum CMake 3.28. vcpkg in manifest mode, without dependencies.
   - **Analysis tools used** — Reading, text search, `git` history, `nm`, `size`, the compilation database, the Ninja log and the test list of the existing build, and results and logs of GitHub Actions. No configure step, build, test or conformance check was run for this review.
4. Placement & Output
   - **Working directory (workdir)** — `/home/dirk/IdeaProjects/libbacktrace`
   - **Report output path** — `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-26T13-26-31.md`
   - **Scope root** — `./`
   - **Path convention for findings** — `./libbacktrace/libbacktrace/dwarf.c:42` for a source location, target `libbacktrace` or a directory for a whole unit.

---

## 1. Executive Summary

The architecture fits its problem well. Four modules with clear contracts (unwinding, object file reader, DWARF reader, memory and file access) are joined by one internal header, and the backends that are interchangeable really vary: file format, unwinder, file view and allocator. The unusual choices, such as an own allocator, own sorting, own decompressors and lock-free publication, follow from the purpose: a backtrace in a signal handler, without dependencies. There is no dependency cycle between the modules, no mutable global state on ELF, and no speculative plugin or dispatch layer in the library. No Critical or High finding was confirmed.

In the library, missing structure dominates. The weightiest case is the lifetime of a state: it was designed for one state per process, but the newer flag `FILE_ONLY` invites one state per file, and nothing can release it (finding 1). The ELF loader encodes the roles of a file in flags (finding 2), and one unreadable unit costs a module all its line information (finding 3). Around the library, excess dominates: package manager infrastructure without a package (finding 5) and tests of the template's own checker (finding 10). The support contract is stated in two documents that disagree (finding 4).

**Compact test verdict**

- **Testability:** Good. Sorting, allocation, decompression, DWARF and all file readers run on Linux without the target system. Unavoidable are a real file or descriptor for the readers, and the real system for listing loaded modules. Isolation needs a library variant at build time, but no change to production code.
- **Use and shape:** Of 96 tests in the build examined, about 44 use data in memory or small crafted files, 31 the test's own program, 12 programs for other systems, 4 replay fuzz inputs, 4 check the platform header and 1 is a functional test. This follows the strategy in `./docs/testing.md`. The local Release run takes seconds; in CI, 106 tests took 35 s in the job `Linux (gcc-13)`.
- **Gaps and anomalies:**
  - the Mach-O code of this commit has not run on macOS (finding 4)
  - the leak check is off, because a state cannot be released (finding 1)
  - no fuzz target for the ELF container (finding 11)
  - over half of the compilations in the test build are repeats (finding 9)
  - XCOFF and other ports never run on their system (question 12)
  - the size of the public interface is not checked (question 14)

## 2. Problem baseline & methodology

**Domain.** The library turns the stack of the running program, or an address in a file, into function, file and line (`./README.md`, `./libbacktrace/libbacktrace/backtrace.h`). Six functions are public. Externally visible results are callbacks and the text of `backtrace_print()`.

**Requirements with sources**

| Requirement | Source |
| --- | --- |
| Usable from a signal handler after a first call outside, if memory comes from `mmap()` | `./README.md`, `./docs/usage.md` |
| No library dependencies | `./vcpkg.json`, `./docs/TOOLSET.md` |
| C17, GCC and Clang only | decision 0001 (CODE-1), `./docs/TOOLSET.md` |
| Functions and parameters as upstream | decision 0001, `./README.md` |
| Upstream changes are ported by hand, one commit at a time | `./README.md`, section "Staying in sync with upstream" |
| A state may be shared by threads without a lock | `./libbacktrace/libbacktrace/private/internal.h` |

Targets for latency, memory, binary size or the size of programs: `[MISSING - please supply]`. No claim about performance is made here. The static archive has about 110 kB of code and data, of which `elf.c` has 53 kB and `dwarf.c` 44 kB (`size`, x86-64, `-O3`).

**Team and scale.** 333 commits on top of upstream, 314 by one author. The library has 19,172 lines of C, tests and test support 13,626, `./.github/` scripts, workflows and actions 6,386, and the package's CMake files and tools 1,818.

**Graphs**

- *Targets:* the workspace adds one package. The library is one target. A test build adds 26 more static variants of it.
- *Includes:* every library source includes `private/config.h` and `private/internal.h`; `internal.h` includes the public header and `platform_config.h`. No public header includes a private one.
- *Links:* readers call `dwarf.c` (`backtrace_dwarf_add`), and `dwarf.c` calls back into the state's symbol function. `fileline.c` calls `backtrace_initialize()`, which the chosen reader defines and which returns through `backtrace_publish()` in `fileline.c`. This mutual link relation lies inside one archive and hinders no test; it is no finding.
- *System interface of the archive:* `mmap`, `dl_iterate_phdr`, the unwinder and a few libc functions (`nm -u`).

**Normal flow, `backtrace_full()`.** `backtrace.c` tests whether memory is available and starts the unwinder → for each frame `backtrace_pcinfo()` in `fileline.c` → on first use `fileline_initialize()` finds and opens the program (up to 11 ways) → the reader takes over the descriptor, reads symbols and sections of all modules → `backtrace_dwarf_add()` builds the address map and appends it to the state → `backtrace_publish()` chooses the functions, `fileline.c` stores them → `dwarf.c` finds the unit, reads its lines and functions once and publishes them with one pointer → the user's callback. Every handoff has an owner. Racing threads may each read the same data, and one copy is lost; the code documents this.

**Failure flow, damaged program file.** A reader reports the error through the callback at once and returns 0 → the reader releases its views and closes the descriptor → `fileline_initialize()` marks the state as failed for good if neither symbols nor lines were found → later calls report "failed to read executable information". The remedy is documented in `./docs/usage.md`, section "Troubleshooting".

**Shutdown.** None by design. On Windows, a destructor unregisters the DLL notification (`./libbacktrace/libbacktrace/pecoff/pecoff.c`).

**Conformance checks**

| Check | Configured | Executed for this content | Result |
| --- | --- | --- | --- |
| Layout rules, `check-layout.cmake` | `build.yml`, job `Layout` | run 51944119336 | checked without a diagnostic |
| Every `LIBBACKTRACE_PLATFORM` value | job `Platform switches` | same run | checked without a diagnostic |
| Installed package, static and shared, with the functional test | job `Standalone against an installation` | same run | success; static log: 95 tests, then 1 test against the installation |
| Layering inside the library, exported symbols, ABI | none | – | outside the check scope |

Run 51944119336 belongs to pull request #29, whose content is identical to the analyzed commit. The run on `master` was still queued. The package check used a C17 consumer; other dialects are unverified.

**Method and limits.** Units were ranked first and then read from the top. `elf.c` and `dwarf.c` were read completely by two separate read-only agents; the statements used here were rechecked in the source. Build times come from a parallel build on one machine and show proportions, not absolute cost. Windows, macOS and AIX configurations were judged from the source only.

**Examined and not reported.** These designs proved justified:

- Own allocator and sort: signal handler and no dependencies.
- Own decompressors: same reason; the tests compare them with the original libraries.
- Backends chosen by configure checks instead of platform directories: decision 0001, PLAT-1, with real combinations.
- The DLL follower on Windows: a documented need, with four tests.
- Size of `dwarf.c`: one responsibility and two external functions.
- `LIBBACKTRACE_IS()`: small, and its protection is tested.
- Long parameter lists in the DWARF load path: the cost is only typing, and the signatures stay close to upstream.

## 3. Statistics

| Severity | Findings | Over-engineering | Under-engineering | Other |
| --- | --- | --- | --- | --- |
| 🔴 Critical | 0 | 0 | 0 | 0 |
| 🟠 High | 0 | 0 | 0 | 0 |
| 🟡 Medium | 5 | 1 (5) | 3 (1, 2, 3) | 1 (4, drift) |
| 🟢 Low | 6 | 3 (7, 9, 10) | 3 (6, 8, 11) | 0 |
| **Total** | **11** | **4** | **6** | **1** |

Open questions: 3 (12 to 14). Systemic patterns: 3.

## 4. Ranking table

| Unit | Score | Rationale | Review depth |
| --- | --- | --- | --- |
| `./libbacktrace/libbacktrace/elf/elf.c` | 5 | Largest unit; container reader, debug file search and three decompressors | full, by a delegated reader, key parts rechecked |
| `./libbacktrace/libbacktrace/dwarf.c` | 5 | Used by every format; core of every lookup | full, by a delegated reader, key parts rechecked |
| `./libbacktrace/libbacktrace/backtrace.h` with generated public headers | 5 | Public API and ABI | full |
| `./libbacktrace/libbacktrace/private/internal.h` | 4 | Central header of all sources, shared state | full |
| `./libbacktrace/libbacktrace/fileline.c`, `state.c` | 4 | Initialization, publication, failure state | full |
| `./libbacktrace/CMakeLists.txt`, `cmake/libbacktrace-configure-checks.cmake` | 4 | Backend selection, package export | full |
| `./libbacktrace/cmake/libbacktrace-unit-tests.cmake`, `libbacktrace-test-functions.cmake` | 4 | 27 library builds, 96 tests | full |
| `./libbacktrace/libbacktrace/pecoff/pecoff.c` | 3 | Follows loaded DLLs, global list | targeted: lines 546-1321, function map |
| `./libbacktrace/libbacktrace/macho/macho.c` | 3 | Port with little execution evidence | targeted: lines 748-1356, function map |
| `./libbacktrace/libbacktrace/xcoff/xcoff.c` | 3 | Port without any execution on AIX | targeted: lines 996-1110 and 1321-1553, function map |
| `mmap.c`, `alloc.c`, `mmapio.c`, `read.c`, `atomic.c`, `posix.c` | 3 | Interchangeable backends | full |
| `./.github/` with vcpkg actions and layout checker | 3 | Amount of tooling per library | targeted: `build.yml` in parts, `setup-vcpkg`, `check-platforms.sh`, comparison with the template |
| `backtrace.c`, `simple.c`, `print.c`, `nounwind.c`, `unknown/unknown.c` | 2 | Small and direct | full |
| `./libbacktrace/libbacktrace/testing/`, unit test sources | 2 | Test support | skimmed; `./libbacktrace/tests/` full |
| `sort.c`, `private/filenames.h` | 1 | Isolated helpers | not reviewed |

## 5. Findings

### 🔴 Critical

None.

### 🟠 High

None.

### 🟡 Medium

- [x] **1.** [`./libbacktrace/libbacktrace/backtrace.h:96-100`, `struct backtrace_state`] Medium, confidence high, Under-engineering, Runtime Responsibility
  - **Short description** — A state can never be released, but `BACKTRACE_FLAG_FILE_ONLY` makes one state per file the normal use. Programs that look into several files grow with each one.
  - **Actual structure** — The state keeps file views, symbol arrays, units, lines and functions for its whole life. The readers hold the views in local variables and drop them once the data refers to them, so the state does not know what it owns. No function releases a state.
  - **Solved problem / justification** — For the running program the design is right: one state per process, read by threads and signal handlers without a lock. Upstream has the same contract. This does not cover a state for a file that is not running; this fork added the flag (`c94e3f0`), and upstream does not have it. Checked: header, usage guide, decision 0001.
  - **Cost** — Memory for the views and tables of every opened file, until the process ends. Two documents disagree: the header expects at most one call of `backtrace_create_state()`, while the example `print_line()` in the usage guide creates a state per call and abandons it. The tests pay too: LeakSanitizer is off for all of them, and the fuzz targets need an allocator of their own.
  - **Evidence** — `./libbacktrace/libbacktrace/backtrace.h:96-100`; `./docs/usage.md:425,448`; `./libbacktrace/cmake/libbacktrace-test-functions.cmake` (`detect_leaks=0`, with the reason); `./libbacktrace/libbacktrace/testing/fuzz_alloc.c` (116 lines); decision 0001, TEST-8. Lost memory therefore has to be found by review: `52494e8` and `770b059` fixed such cases.
  - **Proportionate alternative** — Let the state record the memory and views it keeps, and offer a release function for states of a single file, with the rule that no other call may use the state any more. The cost is one record per kept view and a new public function.
  - **Reversibility** — Adding a function breaks no caller. Waiting makes it dearer: each new reader feature adds memory that is not recorded.
  - **Result** — **Fixed.** `backtrace_free_state()` releases the state of a single file; the state records its memory and views for that. For any other state it reports an error. The tests check that no memory is left, also after each failing allocation.

- [x] **2.** [`./libbacktrace/libbacktrace/elf/elf.c:6236`, `elf_add()`] Medium, confidence medium, Under-engineering, Boundaries & Responsibilities
  - **Short description** — One function of about 600 lines reads five kinds of ELF file. Which kind it is follows from a combination of 17 parameters. Whoever changes one role must check the others.
  - **Actual structure** — The roles are program, loaded module, separate debug file, common debug file and embedded `.gnu_debugdata`. They are expressed by `exe`, `debuginfo`, `fileline_entry`, `memory` and the build ID. The function calls itself for the last three. `found_sym` and `found_dwarf` are reset or accumulated depending on `debuginfo`.
  - **Solved problem / justification** — All roles share the container format, and the contract is documented in detail above the function. A common function is justified; encoding the role in flags and shared output values is not required by it.
  - **Cost** — Calls end in rows such as `NULL, 0, 0, NULL, 0`. Of the 54 commits that touched `elf.c` since it was moved, about 24 changed the loading part, many of them because of the interplay of roles, for example `fd42be2`, `3daf570`, `3ff8c81`, `bb4dea6` and `9b7597f`. The attribution uses present line ranges, so the number is an estimate.
  - **Evidence** — Signature and contract at `./libbacktrace/libbacktrace/elf/elf.c:6210-6251`; calls in `elf_add_debugfile()`, at line 6565, in `phdr_callback()` and in `backtrace_initialize()`. One example of the coupling: `elf_add_debugfile()` judges a debug file by `*found_dwarf`, which its common file sets as well. Whether this can give a wrong result was not tested; that belongs into a defect analysis.
  - **Proportionate alternative** — Describe the input (source, role, expected build ID) and the result of one file in two small structures, and let the caller combine results. Loading and decompressing the debug sections could become a step of its own, as the section scan already is.
  - **Reversibility** — Internal to one file. It makes porting upstream changes to this function harder; formatting and names differ already.
  - **Result** — **Fixed.** `struct elf_source` describes the file with its role, `struct elf_result` what was found in this file alone, and the callers combine the results. Loading the debug sections is a step of its own. A debug file no longer counts because of what its common file has.

- [x] **3.** [`./libbacktrace/libbacktrace/dwarf.c:2702`, `build_address_map()`] Medium, confidence medium, Under-engineering, Boundaries & Responsibilities
  - **Short description** — One unit that cannot be read costs the whole module its lines. A program with a single object file in an unknown DWARF version loses the lines of all its other code.
  - **Actual structure** — Loading walks all unit headers and gives up at the first error. Reading lines and functions happens later, per unit, and there a bad unit affects only itself.
  - **Solved problem / justification** — After a wrong length, the next unit cannot be found; giving up is right there. This does not cover errors inside a unit whose length was valid: the reader has already moved on to the next unit before it checks the version. The header describes the message for an unsupported version, but not that it affects units in a known version.
  - **Cost** — A mixed program, for example with a library built by a newer compiler, falls back to function names. The benefit is greatest at the next DWARF version, because no version above 5 is accepted.
  - **Evidence** — `advance(&info, len)` precedes the check that ends in `./libbacktrace/libbacktrace/dwarf.c:2761`, followed by `goto fail`; the same exit serves abbreviations and address ranges. Per-unit containment: `read_unit_code()` with `unusable_unit_code`. How often such mixed programs occur is not known, hence the medium confidence.
  - **Proportionate alternative** — Report the error and skip the unit if its bounds are known; give up only if they are not. The caller then gets an error although lines are available, which the contract would have to say.
  - **Reversibility** — Local to the loader. The visible change is more results and possibly several errors per module.
  - **Result** — **Fixed.** A unit that cannot be read is left out, and the first such error of a module is reported. The module fails only if no unit is left or the end of a unit is unknown. With that, an error before a frame no longer counts as a skipped frame.

- [x] **4.** [`./README.md:132-134`, `./docs/TOOLSET.md:8-30,79`] Medium, confidence high, Drift, Consistency
  - **Short description** — The documents give different answers to the question which platforms are supported, and the evidence recorded for macOS and fuzzing is outdated.
  - **Actual structure** — The README says that the library supports the BSDs, macOS and AIX. The toolset page counts only what was run as supported and lists AIX, the BSDs and FDPIC as not tested. CI can skip macOS without failing the required check, if GitHub has no runner.
  - **Solved problem / justification** — The rule (TOOL-1) and the exception for macOS (decision 0001) are sensible. The README sentence comes from upstream and dates from July 2024; no rule covers the contradiction.
  - **Cost** — A user on AIX or a BSD reads a promise that the project does not make. A maintainer cannot see from the page what is proven, and must search CI runs instead.
  - **Evidence** — For macOS, the page names a run for `c545d3d` with 50 of 52 tests. Since then the job passed several times, last on `master` for `5f1d773` (run 51938778041). After that, `770b059` and `52494e8` changed code that macOS uses, `macho.c` among it, and the macOS job for this content was cancelled. So the page is too pessimistic about the past and nothing proves the present state. The page also says that the nightly fuzz workflow has not run; it succeeded on 2026-12-25 and 2026-12-26.
  - **Proportionate alternative** — State support in one place, distinguish "proven", "expected to work" and "not supported", and link to it from the README. For macOS, link to the CI history instead of naming one run.
  - **Reversibility** — Text only. The cost of waiting grows with the first release, when the README becomes a promise to users.
  - **Result** — **Fixed.** The README was corrected together with question 12. The toolset page now links to the CI runs for macOS, and says that the fuzz targets run every night.

- [x] **5.** [`./CMakePresets.policy.json:25-28`, `./vcpkg.json`, `./.github/actions/setup-vcpkg/`] Medium, confidence high, Over-engineering, Dependencies & Build Topology
  - **Short description** — The project has no dependencies, yet every preset needs a package manager. Contributors must install vcpkg, and nearly every CI job sets it up.
  - **Actual structure** — All presets inherit the vcpkg toolchain and need `VCPKG_ROOT`. Two composite actions fetch, cache and save vcpkg. The manifest contains only name, version and license.
  - **Solved problem / justification** — Decision 0001 follows the template "in full", and the release SBOM and the vulnerability scan are derived from the vcpkg installation. That justifies the manifest, one SBOM step and perhaps the scan, but not the toolchain in every preset. The template itself allows a project without vcpkg and has a fixture for it, `valid-no-vcpkg`. The test libraries come from the system, not from vcpkg.
  - **Cost** — `setup-vcpkg` is called at 11 places in 5 workflows. In run 51944119336, it ran in 14 jobs with 3 to 7 s each, about 70 s in total: little time, but a network dependency of each job, two actions to maintain and one more tool for each contributor.
  - **Evidence** — `./README.md:77-81` says that the presets need vcpkg "although the library has no dependencies"; the step times come from the GitHub API; the template's rules at `docs/decisions/0001-nested-workspaces.md`, section on conditional markers.
  - **Proportionate alternative** — Take the toolchain out of the base preset and keep vcpkg only where the SBOM is made, or make the SBOM without it. The price is a documented difference from the template in the policy file.
  - **Reversibility** — Easy in both directions; it could return with the first dependency.
  - **Result** — **Not changed, intended.** The finding asked only whether the library itself has dependencies. It is meant mostly for medium and large projects, where a package manager is standard; vcpkg, the SBOM and the vulnerability scan fit that environment, and most contributors have vcpkg already. Rule PRE-9 of the template also demands the toolchain in the base preset. What remains open is another matter: the presets do not help those who use the library, for which there is no vcpkg port, and the port `libbacktrace` of vcpkg builds the upstream library.

### 🟢 Low

- [x] **6.** [`./libbacktrace/libbacktrace/elf/elf.c:1021-5921`] Low, confidence high, Under-engineering, Physical Design & Build Topology
  - **Short description** — Three decompressors make up 4,901 of the 6,965 lines (70 %) of the ELF reader, although only `elf_uncompress_chdr()` needs ELF. The reader calls them at three places.
  - **Justification** — One file keeps the functions static and close to upstream, and no other format uses them. The two parts nevertheless change separately: about 24 commits each, 5 for both, mostly sweeping edits (estimate as in finding 2).
  - **Cost** — The test build compiles `elf.c` 12 times, 34.5 s of 140 s of processing time, the decompressors included each time. Three test-only functions stand in `internal.h` for all formats (from line 455).
  - **Evidence** — Calls at `./libbacktrace/libbacktrace/elf/elf.c:6550,6706,6750`; Ninja log of the build examined.
  - **Proportionate alternative** — Move them into one source file with a small private header. This turns the hooks into the real interface, but upstream changes must then be assigned to two files.
  - **Result** — **Fixed.** The decompressors are in `elf/elf_decompress.c` with the header `private/elf_decompress.h`; the former hooks are the interface.

- [x] **7.** [`./libbacktrace/libbacktrace/atomic.c`, `./libbacktrace/libbacktrace/private/internal.h:21-78`] Low, confidence high, Over-engineering, Home-grown Standard Facility
  - **Short description** — Three levels of atomic operations exist, but every supported compiler uses the first one. The fallback was written for GCC before 4.7, while the oldest supported compilers are GCC 13 and Clang 18.
  - **Justification** — The layer also names the operations and serves states without threads. Closeness to upstream speaks for keeping it. No supported platform needs the fallbacks.
  - **Cost** — `atomic.c` contributes an empty object (32 bytes), two configure checks and about 100 lines that no CI job compiles in full. The layer is also incomplete: `pecoff.c` uses `__sync_fetch_and_add()` directly at five places, partly just to read a number.
  - **Evidence** — Comment at the top of `atomic.c`; `./docs/TOOLSET.md:55-60`; `./libbacktrace/libbacktrace/pecoff/pecoff.c:1082,1083,1098,1109,1145`; both macros are 1 in the generated `config.h`. `backtrace_atomic_store_size_t()` has no caller.
  - **Proportionate alternative** — Keep one level, require it at configure time, and add the missing operation for unsigned numbers.
  - **Result** — **Fixed.** `atomic.c` and the fallbacks are gone; the configuration stops if the compiler lacks the functions.

- [x] **8.** [`./libbacktrace/libbacktrace/`, handling of `struct backtrace_moredata`] Low, confidence medium, Under-engineering, Coupling & Cohesion
  - **Short description** — Whether a state passes additional data is decided anew wherever a result is reported: ten places in eight files fill the structure, and three files have pairs of callbacks for both cases.
  - **Justification** — The flag must keep old callers working, so one decision before the user's callback is needed. Nothing requires it in each reader.
  - **Cost** — A new reader or field means checking all places. The history shows the effort: four upstream commits between 2026-08-31 and 2026-09-03 changed this handling, one of them because it was wrong without debug information (`735c54d`).
  - **Evidence** — `BACKTRACE_MOREDATA_VERSION` is assigned in `backtrace.c:138`, `dwarf.c:1058,4619`, `fileline.c:426`, `elf/elf.c:726`, `macho/macho.c:666`, `pecoff/pecoff.c:530`, `unknown/unknown.c:28` and `xcoff/xcoff.c:456,773`; the pairs are in `backtrace.c`, `fileline.c` and `print.c`.
  - **Proportionate alternative** — Two shared internal functions, one that reports a frame and one that reports a symbol.
  - **Result** — **Fixed.** `backtrace_report_frame()` and `backtrace_report_symbol()` in `state.c` are the only places that decide this.

- [x] **9.** [`./libbacktrace/cmake/libbacktrace-unit-tests.cmake`] Low, confidence high, Over-engineering, Testability & Test Architecture
  - **Short description** — The test build compiles 560 units, of which 274 are distinct. The rest repeats the same command for another library variant.
  - **Justification** — The variants serve real tests: other formats, failing allocations, another view of files. Three pairs do not differ at all, though: `format_` and `crafted_` for `macho`, `pecoff` and `unknown`.
  - **Cost** — About 44 of 110 s of compile time per full build are repeats, in each CI job that builds the tests. `dwarf.c` is compiled 27 times with 13 distinct commands.
  - **Evidence** — Comparison of the commands in `compile_commands.json` without the output name; times from the Ninja log of a parallel build, so the proportion counts.
  - **Proportionate alternative** — Use one variant for each identical pair, and compile the common sources once as an object library.
  - **Result** — **Fixed.** The common sources are compiled once per set of options, and the identical variants are one. The number of compilations fell from about 560 to about 260.

- [x] **10.** [`./.github/layout-fixtures/`, `./.github/scripts/check-layout-fixtures.cmake`] Low, confidence high, Over-engineering, Dependencies & Build Topology
  - **Short description** — 157 of the 461 tracked files test the layout checker of the template, not this project. The files are identical to those of the template.
  - **Justification** — The template keeps the fixtures in adopted projects on purpose, and decision 0001 adopts it in full. The check of this repository's own layout is useful. A second test of an unchanged checker finds nothing that the template's own CI does not find.
  - **Cost** — CI time is negligible (1 s). What remains are exceptions for the directory in five other files, more search results, and copying at each template update. The machinery for nested workspaces has no user here either.
  - **Evidence** — Byte comparison with the template at `c60037f`; exceptions in `generate-test-catalog.py`, `layout.cmake`, `tidy-changed.py`, `fuzz.yml`, `REUSE.toml` and the workflow step in `build.yml:473`.
  - **Proportionate alternative** — Leave the fixtures in the template and check only this repository, ideally as a change of the template's own rule.
  - **Result** — **Fixed.** The template now keeps the fixtures and their runner to itself (`cmake-canonical`, commit `d3240c2`), and they are removed here. The checker stays.

- [x] **11.** [`./libbacktrace/libbacktrace/elf/elf.c:5995-6832`] Low, confidence medium, Under-engineering, Testability & Test Architecture
  - **Short description** — The part of the ELF reader that interprets headers, sections and notes has no fuzz target, although decompressors and DWARF have one.
  - **Justification** — Decision 0001 (TEST-8) explains the missing targets for Mach-O, PE/COFF and XCOFF: they read only from a descriptor. It does not mention ELF, and `elf_add()` can read from memory already.
  - **Cost** — Risk rather than recurring effort: damage is tested only at places that the author's small files contain. The tests with damaged bytes and failing allocations limit this risk considerably.
  - **Evidence** — `./libbacktrace/libbacktrace/elf/CMakeLists.txt` and `./libbacktrace/cmake/libbacktrace-fuzz-targets.cmake` name four targets, none for the container; the parameters `memory` and `memory_size` of `elf_add()`.
  - **Proportionate alternative** — A target that gives the bytes to the ELF reader from memory. For the other formats, a library variant with another file view would serve, as the allocator is already replaced.
  - **Result** — **Fixed.** `elf.fuzz.c`, `macho.fuzz.c` and `pecoff.fuzz.c` give a whole file to the public functions. The target for Mach-O found a defect at once: with a debug section that is there twice, and whose second one cannot be read, the reader used the released first one.

### ❔ Open questions

- [x] **12.** [`./libbacktrace/libbacktrace/xcoff/`, `fileline.c`, FDPIC and DOS branches] Open question, potential severity Medium
  - **Affected unit / scope** — The XCOFF reader (1,553 lines and 870 lines of tests), the HP-UX branch in `fileline.c:30-60`, FDPIC, OS/2 and MS-DOS flags.
  - **Unresolved premise** — Does anybody use or want to maintain these ports in this fork? HP-UX, OS/2 and MS-DOS appear in no document on supported platforms.
  - **Needed evidence** — A decision for each port, or a user or test system.
  - **Potential impact** — With a user, the code is justified and only the wording of finding 4 is wrong. Without one, it is a cost: 32 of 194 commits to the sources since the move touched `xcoff.c`, without a single run on AIX. Closeness to upstream speaks for keeping it.
  - **Decision (maintainer, 2026-12-26)** — Remove the code for AIX (XCOFF), HP-UX, OS/2 and MS-DOS. Keep the BSDs and FDPIC, and call them "not tested" in the README. Implemented, see [decision 0002](../decisions/0002-platforms-and-consumers.md).

- [x] **13.** [`./libbacktrace/CMakeLists.txt`, `target_compile_features(... PUBLIC c_std_17)`] Open question, potential severity Low
  - **Affected unit / scope** — Consumers of the installed target `backtrace::backtrace`.
  - **Unresolved premise** — Which C dialect may a consumer use? The exported target carries `INTERFACE_COMPILE_FEATURES "c_std_17"`, so CMake can raise a project that asks for C11. By reading, the public headers need nothing newer than C99. Decision 0001 justifies C17 with users of older compilers, which the toolset page does not list.
  - **Needed evidence** — A statement of the lowest dialect, and a compile check of an external consumer against the installed package in this mode. Such a check needs the user's approval and was not made.
  - **Potential impact** — If C11 or C99 is meant, the requirement should be private. The template's rule CMK-6 asks for `PUBLIC`, so this would be another documented difference.
  - **Decision (maintainer, 2026-12-26)** — The requirement becomes private. Implemented: the functional tests are compiled as C99 against the installed package, see [decision 0002](../decisions/0002-platforms-and-consumers.md).

- [x] **14.** [Shared library, `./libbacktrace/CMakeLists.txt:38-47`] Open question, potential severity Medium
  - **Affected unit / scope** — Programs linked against `libbacktrace.so.1` that are not rebuilt.
  - **Unresolved premise** — Is the shared library a product with ABI stability? The CMake file says so, but no release and no user document repeats it. No check compares exported symbols or the public structure `backtrace_moredata` with an earlier version. Even the shared build in CI runs only the one functional test.
  - **Needed evidence** — A decision before the first release.
  - **Potential impact** — If ABI stability is promised, a recorded list of symbols and a comparison in CI are missing. If only source and static use are meant, the present state is enough.
  - **Decision (maintainer, 2026-12-26)** — The library is small enough to be linked statically in general. The shared library is therefore no product with a promise of ABI stability. Implemented: the comment in the CMake file and the user documents say so, see [decision 0002](../decisions/0002-platforms-and-consumers.md).

## 6. Systemic patterns

1. **Designed for one state, used for more.** Common cause: contracts from upstream describe the running program, while the fork widened the use to files. Representative: finding 1; the same assumption shows in the switched-off leak check and the fuzz allocator. Counted once, in finding 1. Population: public header, usage guide, test configuration.
2. **The template's scope exceeds the project's.** Mechanisms for dependencies, several packages and nested workspaces came along with the template, although the project has none of these. Two instances with separate cost: findings 5 and 10. Population: `./.github/`, presets and manifest, compared file by file with the template at `c60037f`; most scripts differ from it only in a few lines.
3. **Meaning passed through parameters instead of a described object.** Representative: finding 2, with 17 parameters. In `elf.c`, 6 functions have more than 10 parameters; in `dwarf.c`, 4 of 87 have, and 39 of 87 take the error callback together with its data. Counted by a script over both files. Only finding 2 has a shown cost; the rest is house style from upstream and no finding.
