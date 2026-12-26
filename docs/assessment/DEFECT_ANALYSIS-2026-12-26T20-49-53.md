# Code & Defect Analysis — stacktrail / libstacktrail

1. Identification of the codebase
   - **Repository** `https://github.com/dirkjink/stacktrail.git`
   - **Commit (SHA-1)** `49a82b9ad739e4c22052f91586b2c604fe1149b4`
   - **Reference** `refs/heads/docs/cpp-readme`, no tag at HEAD
   - **Working tree** Clean before the report was created. No staged, unstaged, deleted, renamed or untracked files in scope. No submodules.
2. Scope of the analysis
   - **Scope root and targets** `./libstacktrail/`, `libstacktrail` static and shared
   - **Included** C library, headers and build selection for ELF, Mach-O, PE/COFF and `unknown`
   - **Excluded** `./libstacktrail-cpp/`, external implementations, generated output and test data
   - **Test-scope variant** (b) – Tests as evidence of path coverage. I assume the library behavior to be the subject of the examination.
3. Analysis environment & tools
   - **Target environment** Reference according to `./docs/TOOLSET.md` Ubuntu 24.04, x86-64, System V LP64, glibc 2.39, GCC 13.3, hosted
   - **Build system** CMake 3.28 or later, Ninja and vcpkg in the presets
   - **Analyzed build** C17 as the minimum requirement, `ci` Release and `dev` Debug as well as platform variants
   - **Configuration evidence** `./libstacktrail/CMakeLists.txt`, `./CMakePresets.policy.json`, `./.github/workflows/build.yml`. Effective compiler and linker commands `[MISSING - please supply]`
   - **Analysis tools used** Static source review with Git and text search. No builds or test runs.
4. Placement & output
   - **Working directory (workdir)** `/home/dirk/IdeaProjects/stacktrail`
   - **Report output path** `./docs/assessment/DEFECT_ANALYSIS-2026-12-26T20-49-53.md` (Europe/Berlin, UTC+01)
   - **Scope root relative to the workdir** `./libstacktrail/`
   - **Finding locations** `./` paths with line numbers

## 1. Executive summary

The static review yields nine runtime defects, two of them with high priority. The page-based allocator performs undefined pointer arithmetic when cleaning up an empty DWARF vector. Under glibc, after a memory error, the symbol lookup can permanently return names from a module that has already been replaced. The Windows reader, too, stores an incomplete load state under certain error conditions. Further defects concern the return value of the symbol lookup, the last Mach-O definition, range boundaries and the state of the DWARF line machine, as well as the output without a line number. The concrete examples are based on the source state and the stated target conditions, without runtime reproduction, frequency measurement or evidence of the effective compiler commands. **Test verdict (b)** — The test quality was not assessed. The complete path-related evidence table is in Section 2.

## 2. Scope & methodology

### Delimitation and procedure

The Git state in scope was also unchanged at the final check. Outside the scope, the untracked file `./docs/assessment/DEFECT_ANALYSIS-2026-12-26T20-53-52.md` appeared during the review. It was neither used nor changed.

The subject is the C target `libstacktrail` with the alias `stacktrail::stacktrail` and the installed C interfaces. The 40 files in Section 4 comprise 19 production C files, the associated headers and templates, as well as build and configuration files. 36 received `full`, one `targeted`, three `skimmed`, none `not reviewed`. All 23 files with score 4 or 5 were reviewed in full. The ranking was made before the detailed review, according to control over memory, state transitions, callbacks, format boundaries and platform selection. The review depth denotes the static reading of the implementation, not an execution of all preprocessor variants or a validation of every table value against reference data.

The library has no main program of its own. Examples, tools, C++ implementations, third-party libraries, test data, fuzz corpora, pure test inputs such as `./libstacktrail/libstacktrail/private/platform_config_not_included.c:5` and generated binaries are not objects of the review. Build settings in the repository root, the platform documentation and the usage guide serve to interpret the library target. For test sources and registration, only variant (b) applies. Loader, unwinder, operating system, C runtime and file system are considered at their call boundaries. Statements about their internal implementation, external debug files of concrete programs or third-party demanglers are excluded.

Git status and revision, file inventory, text search and line-numbered source texts formed the local basis. For each candidate, API requirements, build selection, input, callback, error exits and lifetime were traced up to the visible result. The examples below are static flow analyses. For phase 3 there was no explicit approval for execution. There was no configuration, compilation or linking, nor any tests, fuzzing, sanitizers, compiler analysis or reproduction. No build error was found for this commit in the reviewed scope. The actual runtime effect of undefined behavior remains open.

### Target systems and build evidence

The following platforms and versions are project documentation from `./docs/TOOLSET.md:23–30`, `./docs/TOOLSET.md:47–65` and `./docs/TOOLSET.md:80–85`. The ABI details are the usual target models assumed for the analysis. The table is not evidence of any execution on this state.

| Target and runtime | Documented compilers and tool selection | Model and relevant selection |
|---|---|---|
| Ubuntu 24.04.5, glibc 2.39 | GCC 13.3.0/14.2.0, Clang 18.1.3/20.1.2, Ninja | x86-64 System V LP64 as reference, i386 ILP32 also with `-m32`, arm64 LP64. ELF, dl API, mmap, unwind |
| Alpine 3.23.8, musl 1.2.5 | GCC 15.2.0, samurai | x86-64 LP64 and i386 ILP32, ELF. Finding 2 requires additional glibc functions |
| macOS 15.8.3, Darwin, dyld | Apple Clang 17.0.0, Xcode 16.4, Make | arm64 LP64, Mach-O, also universal files and dSYM |
| Windows Server 2025, MSYS2 UCRT64 | GCC 16.2.0 | x86-64 LLP64, PE/COFF, Windows loader, UCRT |
| Windows 11, MSYS2 CLANGARM64 | Clang 23.1.7 | arm64 LLP64, PE/COFF, Windows loader |
| Fallback variants | Selection through CMake probes or an explicit format | `unknown` and missing unwind as error paths. No statement about whether it runs on further operating systems |

All runtime targets considered are hosted. Freestanding startup code, interrupt vectors and board linker scripts are not applicable here. The reference assumptions are little endian, eight bits per byte, 32 bits for `int`, 64 bits for `long`, pointers, `uintptr_t`, `size_t`, `ptrdiff_t` and `time_t`, signed plain `char` and null pointers with zero bits on x86-64/Linux. On LLP64, `long` remains 32 bits; on ILP32, pointers and `long` are 32 bits. No host representation is transferred to object data of a foreign platform.

- **Source selection** — `./libstacktrail/CMakeLists.txt:55–97` and `./libstacktrail/CMakeLists.txt:122–189` select common sources and exactly one format directory. `./libstacktrail/cmake/libstacktrail-configure-checks.cmake` checks, among other things, compiler builtins, system headers, file mapping, VirtualAlloc, unwind and module APIs. The alternatives are `./libstacktrail/libstacktrail/mmap.c` and `./libstacktrail/libstacktrail/alloc.c` for memory, `./libstacktrail/libstacktrail/mmapio.c` and `./libstacktrail/libstacktrail/read.c` for file views, and `./libstacktrail/libstacktrail/stacktrail.c` and `./libstacktrail/libstacktrail/simple.c` or `./libstacktrail/libstacktrail/nounwind.c`. ELF uses its own decoders in `./libstacktrail/libstacktrail/elf/elf_decompress.c`. The presets use Ninja and vcpkg, documented with tool 2026-11-30, registry short ID `0e54c56`. The manifest requires no external codec packages.
- **Interface and dialect** — `./libstacktrail/CMakeLists.txt:98–118` generates configuration, capability, version and export headers. The source and binary trees provide the includes. Hidden visibility, exported API, `LIBSTACKTRAIL_STATIC_DEFINE` for static, `c_std_17` privately as the minimum for all production C translation units, C99 for public headers and, conditionally, `-funwind-tables` are in `./libstacktrail/CMakeLists.txt:114–165`. `_GNU_SOURCE` and, on Apple, additionally `_DARWIN_C_SOURCE` are requested as target definitions before includes. The presets turn C extensions off. The code uses GCC/Clang attributes and builtins. There is no evidence of an enforced C23 mode.
- **Configurations** — `./CMakePresets.policy.json` and `./CMakePresets.json` describe, among other things, Debug static and shared, Release static in the CI preset, multi-config, warnings including `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Wvla`, CI with warnings as errors, clang-tidy, coverage, ASan/UBSan and fuzz instrumentation. `./.github/workflows/build.yml:122–125` and `./.github/workflows/build.yml:193–201` also contain Linux variants with `-O0`, `-O2`, `-O3 -flto=auto` and `-O1 -g` with TSan for threads. Further platform invocations are in `./.github/workflows/build.yml:264`, `./.github/workflows/build.yml:290` and `./.github/workflows/build.yml:332`. According to `./libstacktrail/CMakeLists.txt:172–183`, the internal unit targets require a static library.
- **Missing actual data per target** — `[MISSING - please supply]` for CMake cache and log data matching the commit, generated headers, compiler commands per file, macro dumps, link lines and linker versions. These would provide evidence of the actual tool versions including system libraries and unwinder, triples, include order, forced includes, probe outcomes, link inputs and options. Still open are in particular `__STDC_VERSION__` (C17 201710L, C23 202311L), `__STDC_HOSTED__`, `__STDC_NO_*`, POSIX, file offset and time macros, alignment, enum size, packing, char and time types apart from the reference, optimization, LTO, `NDEBUG`, and the aliasing, overflow, floating-point, common, thread, hardening and sanitizer switches. No finding presupposes a diagnostic, a particular optimization or a disabled assertion.

### Flow, ownership and error boundaries

- **State** — `./libstacktrail/libstacktrail/stacktrail.h:73–125` and `./libstacktrail/libstacktrail/state.c:85–126` distinguish the process-long program state from the freeable file state. The file name remains with the caller. Views and allocations of the file state end only after all users have finished. Callback strings are valid only according to the respective API contract. `MOREDATA` changes how the user data is passed. Without `THREADED`, access is serialized. With the flag, the lists and function pointers use, among other things, acquire/release and compare-and-swap, defined in `./libstacktrail/libstacktrail/private/internal.h:24–36` and `./libstacktrail/libstacktrail/private/internal.h:109–143`, used in `./libstacktrail/libstacktrail/state.c:23–41` and `./libstacktrail/libstacktrail/fileline.c:147–159`. The library runs callbacks in the calling context. Windows additionally registers loader notifications and cleans up their registration on unload (`./libstacktrail/libstacktrail/pecoff/pecoff.c:1164–1250`).
- **Input and output** — Program counters come from the caller or the unwinder. The readers process files, segments, symbols, optional debug data and compressed sections. They manage descriptors and mapped or read-in views. Print functions write to a passed stream, errors to the error channel. There is no persistent data store of its own. The findings on the storage of module states apply for the lifetime of the state. Signal operation has additional limits, in particular for the reserve and output (`./libstacktrail/libstacktrail/stacktrail.h:134–145`, `./libstacktrail/libstacktrail/stacktrail.h:247–253`).
- **Status** — Errors go through callbacks with a system error number or a library value, partly through empty results. A missing symbol with an existing table is a regular callback. During unwinding, the caller can abort with a nonzero return value (`./libstacktrail/libstacktrail/stacktrail.h:155–181`, `./libstacktrail/libstacktrail/stacktrail.h:298–313`).
- **Common ELF/DWARF path for 1, 4, 5 and 8** — Valid file name, `FILE_ONLY`, matching ELF64 little endian without FDPIC, valid section table and an addressable compilation unit (CU). `./libstacktrail/libstacktrail/fileline.c:329–341` initializes on first access through `./libstacktrail/libstacktrail/fileline.c:205–322`. `./libstacktrail/libstacktrail/elf/elf.c:2258–2289` reads with base zero and skips foreign modules. The base macros are in `./libstacktrail/libstacktrail/private/internal.h:435–444`. From `./libstacktrail/libstacktrail/elf/elf.c:1896–1914` the path goes to `./libstacktrail/libstacktrail/dwarf.c:4903–4927`, through `./libstacktrail/libstacktrail/dwarf.c:4870`, `./libstacktrail/libstacktrail/dwarf.c:2854` and `./libstacktrail/libstacktrail/dwarf.c:2776` to the CU address map. The function pointer from `./libstacktrail/libstacktrail/private/internal.h:109–115` is called in `./libstacktrail/libstacktrail/fileline.c:340`. `./libstacktrail/libstacktrail/dwarf.c:4838` and `./libstacktrail/libstacktrail/dwarf.c:4745` lead, on the first matching access, through `./libstacktrail/libstacktrail/dwarf.c:4569` to the line table and, on success, through `./libstacktrail/libstacktrail/dwarf.c:4577` to the function table. Unless expressly stated otherwise, all required memory and file accesses succeed.

### Path-related test evidence · Variant (b)

All rows are based on reading. Search space **S** recursively covers `./libstacktrail/libstacktrail/` with `*.test.c`, `*.fuzz.c`, platform-specific subdirectories and the C helpers in `./libstacktrail/libstacktrail/testing/`. In addition, `./libstacktrail/tests/basics/driver.c`, `./libstacktrail/fuzz/regression_main.c` and the relevant registrations in `./libstacktrail/cmake/libstacktrail-unit-tests.cmake:99–111`, `./libstacktrail/cmake/libstacktrail-unit-tests.cmake:146–147`, `./libstacktrail/cmake/libstacktrail-unit-tests.cmake:479–486` and `./libstacktrail/cmake/libstacktrail-unit-tests.cmake:605` as well as the format directories were consulted. The last column names search terms and the end point within this frame. The negative statement in English refers in each case only to the combination named.

| Risk path and condition | Test and location | Checked result | Search and end point |
|---|---|---|---|
| `./libstacktrail/libstacktrail/state.c:85`, file state and end | `./libstacktrail/libstacktrail/state.test.c:89–120`, `./libstacktrail/libstacktrail/state.test.c:141` | Without a file name no state, no stack trace for the file, freeing null without error, program state reports an error. Page comparison with limit and ASan exception | S, `FILE_ONLY`, `free_state` up to page comparison |
| `./libstacktrail/libstacktrail/fileline.c:147`, publication and parallel calls | `./libstacktrail/libstacktrail/publish.test.c:76–105`, `./libstacktrail/libstacktrail/threads.test.c:139–156` | Expected function pointer per case, no error in the thread trace or after an error of another thread | S, `publish`, `threaded` up to result check |
| `./libstacktrail/libstacktrail/module.c:140`, module and file address | `./libstacktrail/libstacktrail/module.test.c:48–52`, `./libstacktrail/libstacktrail/module.test.c:76–80`, `./libstacktrail/libstacktrail/module.test.c:119` | Status 1, exactly one call with the requested address and without error, file symbol `own_function`, no module for the stack | S, `stacktrail_module`, `own_function` up to callback evaluation |
| `./libstacktrail/libstacktrail/stacktrail.c:100`, `./libstacktrail/libstacktrail/simple.c`, skipping and additional data | `./libstacktrail/libstacktrail/skip.test.c:43–53`, `./libstacktrail/libstacktrail/skip.test.c:122`, `./libstacktrail/libstacktrail/moredata.test.c:163` | Message “no frame” in both variants, number of skipped frames and expected declaration line per entry | S, `skip`, `decl_lineno` up to comparisons |
| `./libstacktrail/libstacktrail/stacktrail.c:105`, interrupted call | `./libstacktrail/libstacktrail/signal.test.c:68–78` | In the corresponding platform branch, function `interrupted` at the expected line | S, `interrupted` up to frame check |
| `./libstacktrail/libstacktrail/mmap.c:201` and vectors | `./libstacktrail/libstacktrail/mmap.test.c:45`, `./libstacktrail/libstacktrail/mmap.test.c:93–112` | Alignment, no overlap, content after growth and exactly one error message in the error case | S, `aligned`, `vector` up to error counter |
| `./libstacktrail/libstacktrail/mmap.c:369`, reserve | `./libstacktrail/libstacktrail/reserve.test.c:95–107`, `./libstacktrail/libstacktrail/reserve.test.c:160–181` | Repetition returns 1 without further maps, complete trace without error when new maps are blocked, error on excessive size | S, `reserve`, `mmap` up to error comparison |
| `./libstacktrail/libstacktrail/mmap.c:397`, full list as in 10 | no test found within the searched scope | unknown | S, `freelist`, `reserve`, `16` up to reserve and allocator cases |
| `./libstacktrail/libstacktrail/mmapio.c:89`, `./libstacktrail/libstacktrail/read.c`, file views | `./libstacktrail/libstacktrail/view.test.c:66–70`, `./libstacktrail/libstacktrail/view.test.c:94–105`, `./libstacktrail/libstacktrail/read.test.c:55–61` | Byte equality, empty view permitted, error on excessive size and on closing again, content or expected read error | S, `view`, `read`, `close` up to result comparison |
| `./libstacktrail/libstacktrail/sort.c`, order | `./libstacktrail/libstacktrail/sort.test.c:203` | Array matches the expected sequence byte for byte | S, `sort` up to `memcmp` |
| `./libstacktrail/libstacktrail/elf/elf_decompress.c`, zlib, Zstd, XZ/LZMA | `./libstacktrail/libstacktrail/elf/elf_zlib.test.c:316`, `./libstacktrail/libstacktrail/elf/elf_zstd.test.c:311`, `./libstacktrail/libstacktrail/elf/elf_zstd.test.c:447`, `./libstacktrail/libstacktrail/elf/elf_lzma.test.c:404` | Comparison of the decompressed bytes with the reference or the original in the respectively enabled case | S, `uncompressed`, `expected` up to `memcmp` |
| `./libstacktrail/libstacktrail/dwarf.c:3659`, missing line table (1) | `./libstacktrail/libstacktrail/dwarf_forms.test.c:397–408`, `./libstacktrail/libstacktrail/dwarf_forms.test.c:438–448` | One frame without a line, line number 0, without a name or with `symbol` given a symbol source | S, `without_lines` up to `check_frame`. The callback result is what is checked |
| `./libstacktrail/libstacktrail/dwarf.c:4577`, depth and faulty neighboring CU | `./libstacktrail/libstacktrail/dwarf_nesting.test.c:236–249`, `./libstacktrail/libstacktrail/dwarf_forms.test.c:495–500` | Expected number of frames, lines and `outer`; at excessive depth one error and one nameless frame. Readable neighboring CU with line and one error message | S, `nested`, `unusable` up to frame and error counters |
| `./libstacktrail/libstacktrail/elf/elf.c:2203`, replacement or memory failure | `./libstacktrail/libstacktrail/elf/elf_dlopen.test.c:149–168`, `./libstacktrail/libstacktrail/elf/elf_dlopen.test.c:227–238` | Successor with its line, symbol and module. On memory failure, sum of calls and errors 1, then line of the same library | S, `test_replaced`, `test_no_memory` up to unloading |
| `./libstacktrail/libstacktrail/elf/elf.c:2161`, error only after symbol publication and then a different successor (2) | no test found within the searched scope | unknown | S, `dlopen`, `mmap_fails`, `replaced` up to plugin change and error control |
| `./libstacktrail/libstacktrail/fileline.c:357`, no table | `./libstacktrail/libstacktrail/elf/elf.test.c:288–289`, `./libstacktrail/libstacktrail/macho/macho.test.c:379–380`, `./libstacktrail/libstacktrail/pecoff/pecoff.test.c:193–194` | Format-specific message “no symbol table” | S, `no symbol table` up to `./libstacktrail/libstacktrail/testing/object_file.c:221`, where the status is discarded |
| `./libstacktrail/libstacktrail/fileline.c:359`, status 0 with a missing table (3) | no test found within the searched scope | unknown | S, `stacktrail_syminfo`, `nosyms` up to helper call and `./libstacktrail/tests/basics/driver.c:73` |
| `./libstacktrail/libstacktrail/dwarf.c:3955`, ranges and inlining | `./libstacktrail/libstacktrail/dwarf_forms.test.c:245–287`, `./libstacktrail/libstacktrail/dwarf_forms.test.c:83–90` | Regular and inline line, at start + 0x34 a frame `outer` with line 13, at + 0x100 line 0 | S, `ranges`, `INLINED` up to `check_unit` |
| `./libstacktrail/libstacktrail/dwarf.c:3955`, single free byte between two ranges (4) | no test found within the searched scope | unknown | S, `ranges`, `rnglists`, `gap` up to range generation and query addresses |
| `./libstacktrail/libstacktrail/dwarf.c:3536`, gap between two valid sequences (5) | no test found within the searched scope | unknown | S, `end_sequence`, `discarded_size` up to `./libstacktrail/libstacktrail/testing/dwarf_unit.c:538–569` |
| `./libstacktrail/libstacktrail/pecoff/pecoff.c:1007`, loading a DLL again and unloading a plugin | `./libstacktrail/libstacktrail/pecoff/pecoff_follow.test.c:80–97`, `./libstacktrail/libstacktrail/pecoff/pecoff_follow.test.c:111`, `./libstacktrail/libstacktrail/pecoff/pecoff_unload.test.c:63–68` | Expected symbol after loading and reloading, unchanged allocation count at the same address, symbol after 300 further DLLs, unloading succeeds | S, `FreeLibrary`, `same DLL` up to counter and symbol comparison |
| `./libstacktrail/libstacktrail/pecoff/pecoff.c:1036`, open error before loading again (6) | no test found within the searched scope | unknown | S, `open`, `follow`, `load`, `fails` up to DLL repetition |
| `./libstacktrail/libstacktrail/macho/macho.c:659`, universal file | `./libstacktrail/libstacktrail/macho/macho_universal.test.c:93` | `universal_module_function` at the expected address in both arrangements | S, `universal` up to `check_symbol` |
| `./libstacktrail/libstacktrail/macho/macho.c:458`, exact entry of the last symbol (7) | no test found within the searched scope | unknown | S, `last symbol`, `_end`, `syminfo` up to `./libstacktrail/libstacktrail/macho/macho.test.c:43–46` and symbol queries |
| `./libstacktrail/libstacktrail/dwarf.c:3479`, several operations per instruction | `./libstacktrail/libstacktrail/dwarf_forms.test.c:122–141`, `./libstacktrail/libstacktrail/dwarf_forms.test.c:83–90` | Also for length 16 and three operations with version 4/5, the lines and frames named above | S, `operations`, `advance` up to `./libstacktrail/libstacktrail/testing/dwarf_unit.c:544–552` |
| `./libstacktrail/libstacktrail/dwarf.c:3548`, second set with a residual index (8) | no test found within the searched scope | unknown | S, `set_address`, `op_index` up to line program and advance cases |
| `./libstacktrail/libstacktrail/print.c:124`, fallback format and input values | `./libstacktrail/libstacktrail/print.test.c:220–227`, `./libstacktrail/libstacktrail/dwarf_forms.test.c:449–451` | With a missing file name, output with `a_symbol+0x12` and module. Separate PC lookup returns file name, line 0 and `symbol` | S, `no_line`, `first_line` up to text and frame comparison |
| `./libstacktrail/libstacktrail/print.c:124`, printing with an existing file name and line 0 (9) | no test found within the searched scope | unknown | S, `print`, `no_line`, `lineno` up to print callback and text check |

## 3. Statistics

| Confirmed type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 2 | 5 | 2 | 9 |
| **Total** | **0** | **2** | **5** | **2** | **9** |

Nine confirmed runtime defects, each counted once. No further confirmed types in the reviewed scope. Separately, one open question and two systemic patterns. Test quality and standalone test defects are outside the scope. Missing test evidence is not a confirmed defect.

## 4. File-ranking table

| File | Score | Rationale and portions examined | Review depth achieved |
|---|---:|---|---|
| `./libstacktrail/libstacktrail/private/internal.h` | 5 | State layout, atomics, callback adapters and ownership | full |
| `./libstacktrail/libstacktrail/fileline.c` | 5 | Lazy initialization, publication, dispatch and errors | full |
| `./libstacktrail/libstacktrail/state.c` | 5 | Lifetime of both kinds of state and release | full |
| `./libstacktrail/libstacktrail/module.c` | 5 | Module registry, loading of later modules and address conversion | full |
| `./libstacktrail/libstacktrail/mmap.c` | 5 | Reserve, free list, vectors and parallel allocation | full |
| `./libstacktrail/libstacktrail/alloc.c` | 5 | Heap variant, vectors and releases | full |
| `./libstacktrail/libstacktrail/elf/elf.c` | 5 | ELF tables, separate files, modules and lookups | full |
| `./libstacktrail/libstacktrail/macho/macho.c` | 5 | Slices, segments, symbols and dSYM | full |
| `./libstacktrail/libstacktrail/pecoff/pecoff.c` | 5 | COFF, DLL lifetime, relocation and lookups | full |
| `./libstacktrail/libstacktrail/dwarf.c` | 5 | Units, ranges, lines, inline chains and caches | full |
| `./libstacktrail/libstacktrail/elf/elf_decompress.c` | 5 | zlib, Zstd and XZ/LZMA, buffers and status | full |
| `./libstacktrail/libstacktrail/stacktrail.h` | 4 | Public contracts, flags and layout | full |
| `./libstacktrail/libstacktrail/stacktrail.c` | 4 | Full unwind, skip and returns | full |
| `./libstacktrail/libstacktrail/simple.c` | 4 | Address unwind, skip and abort | full |
| `./libstacktrail/libstacktrail/print.c` | 4 | Formatting, fallbacks and demangler | full |
| `./libstacktrail/libstacktrail/posix.c` | 4 | File accesses and path encoding | full |
| `./libstacktrail/libstacktrail/mmapio.c` | 4 | File boundaries, mapping and teardown | full |
| `./libstacktrail/libstacktrail/read.c` | 4 | Offset, partial progress and lifetime | full |
| `./libstacktrail/libstacktrail/sort.c` | 4 | Sorting, pivot, recursion and bounds | full |
| `./libstacktrail/libstacktrail/private/platform_config.h` | 4 | Platform, CPU and endian macros | full |
| `./libstacktrail/libstacktrail/private/config.h.in` | 4 | Probe results and feature switches | full |
| `./libstacktrail/CMakeLists.txt` | 4 | Sources, exports, visibility and installation | full |
| `./libstacktrail/cmake/libstacktrail-configure-checks.cmake` | 4 | Feature probes and selection of all alternatives | full |
| `./libstacktrail/libstacktrail/stacktrail_supported.h.in` | 3 | Public capability macros | full |
| `./libstacktrail/libstacktrail/private/elf_decompress.h` | 3 | Handover contracts of the decoders | full |
| `./libstacktrail/libstacktrail/private/filenames.h` | 3 | Path macros | full |
| `./CMakePresets.policy.json` | 3 | Dialect, warnings and instrumentation | full |
| `./.github/workflows/build.yml` | 3 | Platform matrix and build invocations, lines 113–335 and 352–427 | targeted |
| `./libstacktrail/libstacktrail/unknown/unknown.c` | 2 | Error returns | full |
| `./libstacktrail/libstacktrail/nounwind.c` | 2 | Substitute functions | full |
| `./libstacktrail/libstacktrail/elf/CMakeLists.txt` | 2 | ELF sources and decoders | full |
| `./libstacktrail/libstacktrail/macho/CMakeLists.txt` | 2 | Mach-O selection | full |
| `./libstacktrail/libstacktrail/pecoff/CMakeLists.txt` | 2 | PE/COFF selection | full |
| `./libstacktrail/libstacktrail/unknown/CMakeLists.txt` | 2 | Selection of the substitute reader | full |
| `./CMakeLists.txt` | 2 | Workspace and tests | full |
| `./CMakePresets.json` | 2 | Derivations for docs and fuzz | full |
| `./libstacktrail/cmake/libstacktrail-config.cmake.in` | 2 | Package import | full |
| `./libstacktrail/libstacktrail/version.h.in` | 1 | Version constants | skimmed |
| `./vcpkg.json` | 1 | Manifest and dependencies | skimmed |
| `./vcpkg-configuration.json` | 1 | Registry baseline | skimmed |

No incompletely reviewed file with score 4 or 5. For the workflow, the statement is limited to build selection and platform parameters. Version and package metadata were only looked through for the details relevant to the target.

## 5. Findings as a checklist

### 🔴 Critical

None found in the reviewed scope.

### 🟠 High

- [x] **1.** `./libstacktrail/libstacktrail/mmap.c:482` — High · high · Runtime defect · undefined behavior
  - **Symptom → cause** — Cleaning up a line vector that was never populated forms a pointer from a null pointer and the offset zero. The null check in `./libstacktrail/libstacktrail/mmap.c:300` happens only in the release helper that is called.
  - **Violated contract or invariant** — ISO/IEC 9899:2018 (C17) §6.5.6 paras. 7–8 permits this addition only with the required reference to an object or array. A null pointer does not designate an object. The addition is undefined even without a dereference. See [WG14 N2310, difference draft for C17, §6.5.6](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n2310.pdf#page=80).
  - **Feasible path** — Common path from Section 2 through `stacktrail_pcinfo`. After `./libstacktrail/libstacktrail/dwarf.c:2748`, the flag that is set only in `./libstacktrail/libstacktrail/dwarf.c:2605–2610` remains zero. `./libstacktrail/libstacktrail/dwarf.c:3654–3661` initializes the empty vector and, because of the missing optional attribute, jumps to the release in `./libstacktrail/libstacktrail/dwarf.c:3726`. The inline function `./libstacktrail/libstacktrail/private/internal.h:285–290` sets the size to zero and calls the release function. `./libstacktrail/libstacktrail/mmap.c:477–482` computes the aligned offset 0 as `size_t` and evaluates the pointer addition.
  - **Trigger and premises** — Linux x86-64, GCC 13 in C17 mode with `./libstacktrail/libstacktrail/mmap.c`. A DWARF 4 CU with valid abbreviations and PC bounds, without `DW_AT_stmt_list`, for example next to a CU with a line table. The PC lies only in the first CU. Zero bits yield a null pointer here. No lack of memory required.
  - **Evidence status** — Derived statically from a valid input case, assignments and the language rule. The alternative release in `./libstacktrail/libstacktrail/alloc.c:232–237` does not have this expression.
  - **Impact** — The intended fallback to a frame without line information passes through undefined behavior. This is not evidence of a particular crash or wrong return value.
  - **Rating rationale** — High priority because of undefined behavior on a permissible edge path that is limited to certain debug data and the allocator. High confidence due to the fully determined empty vector.
  - **Fix strategy** — Handle the empty vector before any address computation and guarantee its reset state. Separately preserve the release of existing blocks with logical size zero.
  - **Result** — **Fixed.** `stacktrail_vector_release()` returns early for a vector without memory. `mmap.test.c` releases an empty one.

- [x] **2.** `./libstacktrail/libstacktrail/elf/elf.c:2161` — High · high · Runtime defect · correctness
  - **Symptom → cause** — After a plugin has been replaced, the library can report the new module and at the same time a function name from the old plugin. The symbols of the latter were published; the module entry required for later invalidation is missing.
  - **Violated contract or invariant** — `./docs/usage.md:674–680` promises, under newer glibc, the detection of a different module at the same address. The exception named there for a changed file does not apply with different paths. The dependency on a segment is also documented in `./libstacktrail/libstacktrail/elf/elf.c:2209–2211`.
  - **Feasible path** — After the first initialization, the program loads A. `stacktrail_syminfo` gets through `./libstacktrail/libstacktrail/fileline.c:346–359` and `./libstacktrail/libstacktrail/elf/elf.c:730` to `./libstacktrail/libstacktrail/elf/elf.c:2182–2204`. `./libstacktrail/libstacktrail/elf/elf.c:2137–2158` creates an object with an initially cleared unload flag (`./libstacktrail/libstacktrail/elf/elf.c:1990`). `./libstacktrail/libstacktrail/elf/elf.c:716` links it to the symbols. `./libstacktrail/libstacktrail/elf/elf.c:1798–1806` keeps the names and appends the table through `./libstacktrail/libstacktrail/state.c:23–41`. Only then does the debug view fail through `./libstacktrail/libstacktrail/elf/elf.c:1896–1899`, `./libstacktrail/libstacktrail/elf/elf.c:1447` and `./libstacktrail/libstacktrail/elf/elf.c:451` in `./libstacktrail/libstacktrail/mmapio.c:89–92`. `./libstacktrail/libstacktrail/elf/elf.c:2118–2123` remembers `ENOMEM`. The cleanup from `./libstacktrail/libstacktrail/elf/elf.c:1925` onward leaves the table in place. `./libstacktrail/libstacktrail/elf/elf.c:2161` returns zero, `./libstacktrail/libstacktrail/elf/elf.c:2204–2206` skips the registration in `./libstacktrail/libstacktrail/elf/elf.c:2213`. After the end of the query, A is unloaded and B is loaded. On the next lookup, `./libstacktrail/libstacktrail/module.c:117–134` can invalidate only registered segments. The test from `./libstacktrail/libstacktrail/private/internal.h:452–454` still sees zero as the flag value for A. The search in `./libstacktrail/libstacktrail/elf/elf.c:732–750` returns the first matching entry, that is, A before B.
  - **Trigger and premises** — Program state under glibc 2.39, ELF without FDPIC, `HAVE_DL_FIND_OBJECT` and `HAVE_DL_ITERATE_PHDR` active (`./libstacktrail/libstacktrail/private/platform_config.h:24`, `./libstacktrail/libstacktrail/elf/elf.c:90–94` and `./libstacktrail/libstacktrail/elf/elf.c:2114`). See [GNU C Library 2.39, Dynamic Linker Introspection, _dl_find_object](https://www.sourceware.org/glibc/manual/2.39/html_node/Dynamic-Linker-Introspection.html). No older match. Two libraries with different names and the same load base, each with a differently named symbol in the range base + [0x1200, 0x1220). Query at +0x1204. A has embedded debug sections with a span of less than 512 MiB. Only their mapping fails, B is readable. No further query for A and no unloading during a query.
  - **Evidence status** — Static flow given a mapping error and address reuse. The function pointer publication in `./libstacktrail/libstacktrail/elf/elf.c:2157–2159` through `./libstacktrail/libstacktrail/private/internal.h:125–132` preserves the search function even after partial success. The alternative omitted segment registration on failure of `./libstacktrail/libstacktrail/elf/elf.c:2213` has the same need for association.
  - **Impact** — Even after the system has recovered, further symbol queries of the state can return the old name. The module query can already assign B (`./libstacktrail/libstacktrail/module.c:140–146`).
  - **Rating rationale** — Rare combination of a late resource error and address reuse, but persistently inconsistent diagnostics in later successful queries. High confidence due to separate lists, unchanged flag and fixed search order.
  - **Fix strategy** — Tie the publication to a successful registration for later invalidation. Reliably deactivate already visible data of an aborted attempt even when the segment creation failed, and allow reading again.
  - **Result** — **Fixed.** A module counts as read only when its segment is registered. Without memory for the new module, the previous one is still marked as unloaded, and the next lookup reads the new one again. `elf_dlopen.test.c` checks both and fails without the fix. Modules that get no record at the start are left to a later lookup too; no test shows that.

### 🟡 Medium

- [x] **3.** `./libstacktrail/libstacktrail/fileline.c:359` — Medium · high · Runtime defect · error handling
  - **Symptom → cause** — `stacktrail_syminfo` reports success although only the error callback “no symbol table” was called. The internal function pointer has no return value.
  - **Violated contract or invariant** — `./libstacktrail/libstacktrail/stacktrail.h:38–41` and `./libstacktrail/libstacktrail/stacktrail.h:298–313` require 0 for the error. With an existing table and an unknown address, by contrast, a regular symbol callback with an empty name is intended.
  - **Feasible path** — `./libstacktrail/libstacktrail/fileline.c:346–357` reaches the reader after successful initialization. If symbol sections are missing, `./libstacktrail/libstacktrail/elf/elf.c:1749–1750` skips the symbol intake. `./libstacktrail/libstacktrail/elf/elf.c:2287–2289` and `./libstacktrail/libstacktrail/fileline.c:147–156` install `elf_nosyms`. `./libstacktrail/libstacktrail/elf/elf.c:515–520` finds no list because `./libstacktrail/libstacktrail/elf/elf.c:2182` returns immediately for the file state. The reader reports the error value −1. The call through `./libstacktrail/libstacktrail/private/internal.h:48` and `./libstacktrail/libstacktrail/private/internal.h:117–123` always ends in `./libstacktrail/libstacktrail/fileline.c:359` with 1.
  - **Trigger and premises** — Readable ELF file in mode `FILE_ONLY`, complete DWARF information, neither a static nor a dynamic symbol table nor an external symbol source. Second query on the same state with normal, returning callbacks, so that no first-initialization warning is involved.
  - **Evidence status** — Statically unambiguous. Corresponding error callbacks also exist in `./libstacktrail/libstacktrail/macho/macho.c:292` and `./libstacktrail/libstacktrail/pecoff/pecoff.c:212`.
  - **Impact** — A caller that relies on the status to choose an alternative resolution receives no result and no error status.
  - **Rating rationale** — Clearly delimited defect for files without a symbol table. The error callback makes detection possible. The only return after the dispatch is constant.
  - **Fix strategy** — Pass the result of the actual symbol query through to the public function. Treat a missing table, an unsuccessful name search and accompanying warnings during the first initialization separately.
  - **Result** — **Fixed.** The internal search functions return a result, which `stacktrail_syminfo()` passes on.

- [x] **4.** `./libstacktrail/libstacktrail/dwarf.c:3955` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — A PC outside both inline ranges gets an additional inline frame. The merging also accepts a start that is one above the already exclusive end. `./libstacktrail/libstacktrail/dwarf.c:1523` uses the same rule for CU ranges.
  - **Violated contract or invariant** — [DWARF 5 (2017), §2.17.3, Range List Entries](https://dwarfstd.org/doc/DWARF5.pdf#page=70) describes half-open address ranges. `./libstacktrail/libstacktrail/dwarf.c:4468` and `./libstacktrail/libstacktrail/dwarf.c:4706` also treat the upper bound as exclusive. According to `./libstacktrail/libstacktrail/stacktrail.h:168–178`, the reported function name must belong to the PC.
  - **Feasible path** — Common path through `./libstacktrail/libstacktrail/dwarf.c:4577`. `./libstacktrail/libstacktrail/dwarf.c:4169` assigns the inline child to the outer function. `./libstacktrail/libstacktrail/dwarf.c:4309–4311` and `./libstacktrail/libstacktrail/dwarf.c:2537` lead to `./libstacktrail/libstacktrail/dwarf.c:2469–2479`. The base addition from `./libstacktrail/libstacktrail/private/internal.h:444` preserves the bounds. `./libstacktrail/libstacktrail/dwarf.c:3953–3959` extends the first range to the end of the second. After the outer function has been chosen in `./libstacktrail/libstacktrail/dwarf.c:4795`, `./libstacktrail/libstacktrail/dwarf.c:4808` calls the inline search through `./libstacktrail/libstacktrail/dwarf.c:4503` and `./libstacktrail/libstacktrail/dwarf.c:4481`. `./libstacktrail/libstacktrail/dwarf.c:4465–4474` accepts the PC. `./libstacktrail/libstacktrail/dwarf.c:4524` reports the child before the outer frame in `./libstacktrail/libstacktrail/dwarf.c:4814`.
  - **Trigger and premises** — DWARF 5, outer function and CU [0x1000, 0x1030), valid line of the outer function at 0x1010. A named inline child with two consecutive `DW_RLE_start_end` entries [0x1000, 0x1010) and [0x1011, 0x1020). The only free PC 0x1010 lies in the generated interval [0x1000, 0x1020).
  - **Evidence status** — Static interval arithmetic for both comparisons. The frame error described needs only the merging of the function ranges.
  - **Impact** — The reported call chain contains a function that is not active at this address. The CU variant can likewise widen the candidate selection.
  - **Rating rationale** — Limited to exactly one free byte and a matching order, for example in x86 code. The integer values directly yield a false match.
  - **Fix strategy** — In both places, represent jointly only ranges of the same owner that adjoin without a gap, and use the exclusive upper bound consistently.
  - **Result** — **Fixed.** Ranges are merged only if one starts exactly where the other ends. A test in `dwarf_forms.test.c` looks up the byte in the gap.

- [x] **5.** `./libstacktrail/libstacktrail/dwarf.c:3536` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — The last source line before an address gap continues to apply up to the next line entry. The line machine resets its registers at the end of a sequence but stores no boundary for the search.
  - **Violated contract or invariant** — [DWARF 5 (2017), §§6.2.2 and 6.2.5.3 no. 1](https://dwarfstd.org/doc/DWARF5.pdf#page=182) marks with `end_sequence` the first address after a sequence. `./libstacktrail/libstacktrail/stacktrail.h:166–167` provides for 0 when the line is unknown.
  - **Feasible path** — Common path through `./libstacktrail/libstacktrail/dwarf.c:3686`. `./libstacktrail/libstacktrail/dwarf.c:3570–3575` stores regular lines. `./libstacktrail/libstacktrail/dwarf.c:3536–3546` discards the end address on the assumption that the CU already supplies it. `./libstacktrail/libstacktrail/dwarf.c:3701–3722` merely adds a terminating value for the entire table and sorts. `./libstacktrail/libstacktrail/dwarf.c:4706` admits the PC within the CU. `./libstacktrail/libstacktrail/dwarf.c:4775` calls `./libstacktrail/libstacktrail/dwarf.c:1837–1849`, where only the next stored line sets a limit. Without a matching function entry, `./libstacktrail/libstacktrail/dwarf.c:4796–4799` reports the earlier line.
  - **Trigger and premises** — DWARF 5, one CU [0x1000, 0x1030), without a further overlapping CU. First regular line 10 at 0x1000, end of sequence 0x1010. Second sequence with line 20 at 0x1020 and end 0x1030. No mapping for PC 0x1014, no inline function.
  - **Evidence status** — Static. The sorted table contains 0x1000, 0x1020 and the end value as boundaries. The comparison for 0x1014 returns the match from 0x1000.
  - **Impact** — The API reports line 10 for an address without a valid source line. The same effect is possible between the last sequence and a later CU end.
  - **Rating rationale** — Requires a gap within the CU range. The wrong line looks like a regular match. The missing intermediate boundary is directly visible in the storage path.
  - **Fix strategy** — Preserve exclusive end addresses per sequence and take them into account in the search. With immediately adjoining sequences, the new start line must remain valid.
  - **Result** — **Fixed.** The end of a sequence is stored as a boundary. Behind it, a frame has the function but line 0. Tested in `dwarf_forms.test.c`.

- [x] **6.** `./libstacktrail/libstacktrail/pecoff/pecoff.c:1036` — Medium · high · Runtime defect · error handling
  - **Symptom → cause** — Windows remembers a DLL as read even if its file could not be opened. A later load event with an identical path and handle therefore skips the first possible successful read attempt.
  - **Violated contract or invariant** — `./libstacktrail/libstacktrail/stacktrail.h:336–341` and `./docs/usage.md:686–690` describe the detection of DLLs loaded later with `THREADED`. `./libstacktrail/libstacktrail/pecoff/pecoff.c:958–961` and `./libstacktrail/libstacktrail/pecoff/pecoff.c:1033–1035` presuppose a file that has already been read for the entry.
  - **Feasible path** — After the registration through `./libstacktrail/libstacktrail/pecoff/pecoff.c:1340` and `./libstacktrail/libstacktrail/pecoff/pecoff.c:1220`, `./libstacktrail/libstacktrail/pecoff/pecoff.c:1164–1176` records the load. `stacktrail_module` calls the reader through `./libstacktrail/libstacktrail/fileline.c:380`, `./libstacktrail/libstacktrail/module.c:140`, `./libstacktrail/libstacktrail/pecoff/pecoff.c:1299` and `./libstacktrail/libstacktrail/pecoff/pecoff.c:1112–1125`. `./libstacktrail/libstacktrail/posix.c:219–236` returns a negative descriptor after an error in `./libstacktrail/libstacktrail/posix.c:150–156`. As a result, `./libstacktrail/libstacktrail/pecoff/pecoff.c:1022` and the segment creation in `./libstacktrail/libstacktrail/pecoff/pecoff.c:691` do not take place. Nevertheless, handle and path get into the list through `./libstacktrail/libstacktrail/pecoff/pecoff.c:1036–1038` and `./libstacktrail/libstacktrail/pecoff/pecoff.c:981–991`. `./libstacktrail/libstacktrail/pecoff/pecoff.c:1140–1142` consumes the event. After loading again, `./libstacktrail/libstacktrail/pecoff/pecoff.c:1007–1009` abort because of `./libstacktrail/libstacktrail/pecoff/pecoff.c:965–969`. `./libstacktrail/libstacktrail/module.c:141–143` reports no module.
  - **Trigger and premises** — Windows x86-64 UCRT64, active DLL follower, initialized program state with `THREADED`. Short unchanged path, initially no competing segment. On the first lookup, only the opening fails, for example with temporarily exhausted file descriptors. Path queries and memory allocation succeed. Only after the return, unload, free resources, load the same DLL again at the same base and query again.
  - **Evidence status** — Static, with two separate load events without parallelism or overflow. The list comparison needs only handle and path. The documented possibility of old names at reused addresses does not explain this case, in which no predecessor was ever read.
  - **Impact** — Even a loaded DLL that is now readable remains unknown under this key. The module resolution returns file name null and file address 0.
  - **Rating rationale** — A temporary file error and reuse of the same handle are additional conditions. The wrong entry persists. The skipped call is directly evidenced in the control flow.
  - **Fix strategy** — Add only modules that were read with sufficient success to the list. After a temporary error, allow later processing.
  - **Result** — **Fixed.** If a DLL cannot be read for lack of memory or file descriptors, the next lookup tries again. Other errors still count as final, and so does one while the state is first initialized. No test produces this error on Windows.

- [x] **7.** `./libstacktrail/libstacktrail/macho/macho.c:458` — Medium · high · Runtime defect · correctness
  - **Symptom → cause** — The exact start of the last defined Mach-O symbol is not found. The search comparison rejects every entry directly before the end marker, even with an identical address.
  - **Violated contract or invariant** — `./libstacktrail/libstacktrail/stacktrail.h:289–307` describes the assignment of a symbol to the address, `./docs/usage.md:280` includes functions. The last definition value is known. The unknown length explains the caution with later addresses but leaves the explicit start value unambiguous.
  - **Feasible path** — `stacktrail_syminfo` through `./libstacktrail/libstacktrail/fileline.c:346–359`, in file mode `./libstacktrail/libstacktrail/macho/macho.c:1413–1423`. The reader accepts the section definition in `./libstacktrail/libstacktrail/macho/macho.c:479–480`, stores name and address in `./libstacktrail/libstacktrail/macho/macho.c:596–602` and adds an empty end marker with the maximum address in `./libstacktrail/libstacktrail/macho/macho.c:616–626`. The search in `./libstacktrail/libstacktrail/macho/macho.c:659–661` checks the only entry when the count is one. The comparison in `./libstacktrail/libstacktrail/macho/macho.c:451–460` returns −1 because of the successor. `./libstacktrail/libstacktrail/macho/macho.c:667–668` reports an empty name.
  - **Trigger and premises** — macOS arm64, supported Mach-O file in mode `FILE_ONLY` with a valid `LC_SYMTAB`, exactly one named defined function `_only` of type `N_SECT` at 0x1000, no aliases, no further symbol source. Query exactly at 0x1000, base zero.
  - **Evidence status** — Static for the single-element case. `./libstacktrail/libstacktrail/macho/macho.test.c:43–46` documents the purpose of the additional end symbol in the test setup. The finding is expressly limited to the identical start address.
  - **Impact** — A caller receives no function name despite the unambiguous table entry. With only one definition, this affects the only function.
  - **Rating rationale** — Limited to the highest defined symbol, relevant for example when a function pointer is queried directly. The single-element search requires no assumption about range length or the sorting of equivalent entries.
  - **Fix strategy** — Accept the exact value of a real definition even before the end marker. For larger addresses, continue to require a reliable upper bound.
  - **Result** — **Fixed.** The start of the last symbol is found; behind it, still nothing is reported, because its end is unknown. Tested in `macho.test.c` and with four files of object-testfiles.

### 🟢 Low

- [x] **8.** `./libstacktrail/libstacktrail/dwarf.c:3548` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — A second `DW_LNE_set_address` carries over the previous operation index and can shift the next line address by one instruction.
  - **Violated contract or invariant** — [DWARF 5 (2017), §§6.2.5.1, 6.2.5.2 and 6.2.5.3 no. 2](https://dwarfstd.org/doc/DWARF5.pdf#page=182) sets the operation index to zero when the address is set.
  - **Feasible path** — Common path through `./libstacktrail/libstacktrail/dwarf.c:3686`. `./libstacktrail/libstacktrail/dwarf.c:3356` reads three operations. `./libstacktrail/libstacktrail/dwarf.c:3547–3553` resets only the address. `./libstacktrail/libstacktrail/dwarf.c:3578–3583` uses the old remainder through `./libstacktrail/libstacktrail/dwarf.c:3475–3482`. `./libstacktrail/libstacktrail/dwarf.c:3614–3617` can clear the index afterward; the already wrong address remains. `./libstacktrail/libstacktrail/dwarf.c:3570–3575` stores it. `./libstacktrail/libstacktrail/dwarf.c:4775–4789` finds no line before the first entry.
  - **Trigger and premises** — ELF64 file state according to `./libstacktrail/libstacktrail/stacktrail.h:83–93`, DWARF 5, CU [0x1000, 0x1100), minimum length 16, at most three operations. Set address 0x1000, advance one operation, then, before the first line, set to 0x1020 and advance five operations. Then a fixed byte advance of 0 to clear the index, emit line 7 and end the sequence later.
  - **Evidence status** — Static. Expected is 0x1020 + 16 × ⌊5/3⌋ = 0x1030; actually, the remainder 1 yields the value 0x1020 + 16 × ⌊6/3⌋ = 0x1040.
  - **Impact** — At 0x1030, line 0 is reported instead of 7.
  - **Rating rationale** — Rare line programs with more than one operation per instruction. The offset follows directly from the integer division.
  - **Fix strategy** — Reset the operation index each time the address is set, in accordance with the DWARF state machine.
  - **Result** — **Fixed.** `DW_LNE_set_address` sets the operation index to 0. Tested in `dwarf_forms.test.c`.

- [x] **9.** `./libstacktrail/libstacktrail/print.c:124` — Low · high · Runtime defect · correctness
  - **Symptom → cause** — With a known file name and an unknown line, the library prints a file with line 0. The choice of format depends only on the file pointer.
  - **Violated contract or invariant** — `./libstacktrail/libstacktrail/stacktrail.h:166–167` defines 0 as a missing line. `./libstacktrail/libstacktrail/stacktrail.h:220–224` and `./libstacktrail/libstacktrail/stacktrail.h:247–248` require in this case the symbol with offset and the module with file address, as far as available.
  - **Feasible path** — `./libstacktrail/libstacktrail/print.c:152` or `./libstacktrail/libstacktrail/print.c:164` leads through `./libstacktrail/libstacktrail/stacktrail.c:100–122` to the PC resolution. `./libstacktrail/libstacktrail/dwarf.c:4775–4789` reports the CU file name and line 0. `./libstacktrail/libstacktrail/print.c:139` passes the values to `./libstacktrail/libstacktrail/print.c:124–132`. The branch to the symbol resolution is skipped.
  - **Trigger and premises** — ELF program state with symbol and module, named CU and function from 0x1000, first line from 0x1008. An x86-64 call in the prologue before the first line yields the relative address 0x1004 after the PC correction. No omitted user frames.
  - **Evidence status** — Static branch comparison. The concrete input combination for printing also occurs as an expected callback result in `./libstacktrail/libstacktrail/dwarf_forms.test.c:449–451`.
  - **Impact** — The printout loses the symbol offset and module address. The PC remains visible.
  - **Rating rationale** — Local output defect with an unambiguous format decision when the line is missing.
  - **Fix strategy** — Use the documented fallback format for line 0 as well and include existing symbol and module values.
  - **Result** — **Fixed.** `stacktrail_print()` shows the symbol and the offset for a frame without a line, unless the symbol table has another function there, such as for an inlined one. Tested in `print.test.c`.

### ❔ Open questions

- [x] **10.** `./libstacktrail/libstacktrail/mmap.c:397` — Medium · Open question · resources
  - **Missing premise** — Can a regular program state, through public calls, fill the free list with 16 non-reserved blocks, the smallest of which is at least as large as the usable part of a new, small reserve, without a suitable reserve already existing?
  - **Missing evidence** — A reachable sequence of allocations and releases with concrete block sizes before `./libstacktrail/libstacktrail/mmap.c:369–377`, or an invariant that rules it out. To be considered are the splitting in `./libstacktrail/libstacktrail/mmap.c:225–246`, the return of pages in `./libstacktrail/libstacktrail/mmap.c:304–322` and the limit in `./libstacktrail/libstacktrail/mmap.c:143–155`.
  - **Potential impact if confirmed** — `./libstacktrail/libstacktrail/mmap.c:390–402` could report success although the newly earmarked block was discarded when being added to the free list and is not available for later calls despite `./libstacktrail/libstacktrail/stacktrail.h:134–150`. The existing free blocks can still satisfy individual requests.
  - **Result** — **Fixed.** If the free list is full of blocks that are large enough, `stacktrail_reserve()` requests no memory: the block would be lost, and with each further call another one. Later calls had memory in that state before, too. `reserve.test.c` fills the list with internal calls; whether a program can reach the state through public calls was not examined.

## 6. Systemic patterns

1. **Incomplete module data after read errors** — Two verified flows in findings 2 and 6. Compared were the publication of the name data, the registration of the module and the repeated query after errors in the production ELF, Mach-O and PE/COFF readers and in `./libstacktrail/libstacktrail/module.c`. Under ELF, a symbol table remains without a registered segment (`./libstacktrail/libstacktrail/elf/elf.c:1806` and `./libstacktrail/libstacktrail/elf/elf.c:2204`). Under Windows, an entry remains about a supposedly completed read operation (`./libstacktrail/libstacktrail/pecoff/pecoff.c:1038`). The count is per independent load flow. Further error exits of the same ELF flow were not counted separately.
2. **Loss of exclusive address bounds** — Three verified places in two findings (4 and 5). In `./libstacktrail/libstacktrail/dwarf.c`, the insertion, merging, sorting and searching of CU, function and line ranges were traced. Two conditions bridge a real one-byte gap (`./libstacktrail/libstacktrail/dwarf.c:1523` and `./libstacktrail/libstacktrail/dwarf.c:3955`). An end of sequence is lost before the line search (`./libstacktrail/libstacktrail/dwarf.c:3536`). Counted were the places where the boundary information is lost, each once regardless of the number of later lookups.

For both patterns, only the individually traced cases are counted. Neither further text matches nor the open question are included in these totals.
