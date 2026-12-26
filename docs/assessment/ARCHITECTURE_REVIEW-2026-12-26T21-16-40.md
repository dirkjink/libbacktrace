# Architecture & Appropriateness Analysis: libstacktrail-cpp

1. Identification of the Codebase
   - **Repository:** `https://github.com/dirkjink/stacktrail.git`
   - **Commit (full object ID, SHA-1 object format):** `49a82b9ad739e4c22052f91586b2c604fe1149b4`
   - **Reference (Branch/Tag):** `refs/heads/docs/cpp-readme` / no tag at HEAD
   - **Working tree:** Clean within scope at 2026-12-26 21:16:40 CET. At the initial inventory the only untracked files were `./docs/assessment/CODE_STYLE-2026-12-26T21-09-29.md`, `./docs/assessment/DEFECT_ANALYSIS-2026-12-26T20-49-53.md` and `./docs/assessment/DEFECT_ANALYSIS-2026-12-26T20-53-52.md`, all outside scope. A further untracked file, `./docs/assessment/CODE_STYLE-2026-12-26T21-06-03.md`, appeared outside scope during the review. The scoped tree and project rules are recoverable from Git. Without an archived snapshot the full workspace including untracked files cannot be reconstructed from this commit.
   - **Applied architectural rules:** Clean at this commit, including ADRs 0001–0004 in `./docs/decisions/`, `./CONVENTION.md`, `./docs/usage.md`, `./docs/testing.md`, `./docs/TOOLSET.md`, the workspace and package CMake inputs, `./CMakePresets.json`, `./CMakePresets.policy.json`, `./.clang-tidy`, `./libstacktrail-cpp/.clang-tidy`, `./.github/scripts/` and `./.github/workflows/`. ADR 0001 pins the [cmake-canonical specification](https://github.com/dirkjink/cmake-canonical/tree/d19ff6cdaee2046ce890974500596c1391d54928/docs/spec) to SHA-1 `d19ff6cdaee2046ce890974500596c1391d54928`. Rules were read from that Git object in `./../cmake-canonical/`. CODE-34 determines the language of this report.
2. Scope of the Analysis
   - **Included:** The compiled library, public API and private helper in `./libstacktrail-cpp/libstacktrail-cpp/`, package build and distribution rules in `./libstacktrail-cpp/CMakeLists.txt` and `./libstacktrail-cpp/cmake/`, the package README, documentation in `./libstacktrail-cpp/docs/`, local profiles and all six possible test targets.
   - **Excluded:** License analysis of `./libstacktrail-cpp/LICENSE`, generated output under `./build/`, unrelated packages, third-party implementations and external products. The C backend under `./libstacktrail/`, workspace automation and project documentation are context for boundary checks only. No independent audit of the C readers, platform code, functional correctness, style or security.
   - **Test code:** Included as a full analysis subject. The two adjacent unit sources and two drivers in `./libstacktrail-cpp/tests/` were also used to assess production testability.
3. Analysis Environment & Tools
   - **Target Environment:** Ubuntu 24.04.5 LTS, x86-64, glibc 2.39. Local GCC 13.3.0 and 14.2.0 with corresponding libstdc++ headers, libstdc++ runtime 14.2.0, Clang 20.1.2. Installed versions from package metadata. No build tree, compilation database or runner log was available. Effective per-target flags, exact compiler and standard library pairing per runner **[MISSING - please supply]**.
   - **Supported toolchain matrix (per target):** C++17 minimum for the library, consumer interface and static unit programs. Functional drivers request C++17, with C++20 and C++23 variants for basics. GCC 13–16, Clang 18, 20 and 23, Apple Clang 17. See section 2 for versions, supported platforms, library assumptions and configuration limits. Sources include `./docs/TOOLSET.md:21–30`, `./docs/TOOLSET.md:61–66` and `./libstacktrail-cpp/CMakeLists.txt:94–126`.
   - **Distribution model & compatibility promises:** Installed CMake package `libstacktrail-cpp` 0.1.0, static by default or shared, exported as `stacktrail::stacktrail-cpp`. Separate C backend `libstacktrail` 1.0. Rebuild consumers after updates. No stable shared ABI. Matching C++ standard library required. No package-owned persistent protocol. See `./libstacktrail-cpp/CMakeLists.txt:32–60`, `./docs/usage.md:463–467`, `./docs/decisions/0002-platforms-and-consumers.md:20–22` and `./docs/decisions/0004-library-for-cpp.md:14–27`.
   - **Build system:** Local CMake 4.5.1, Ninja 1.11.1. Minimum CMake 3.28, 3.30 for tidy. The presets use vcpkg tool 2026-11-30 per `./docs/TOOLSET.md:45–52`. Registry baseline `0e54c56a29db185d784a3afeb864b8ca822c1866` in `./vcpkg-configuration.json`. No dependency ports in `./vcpkg.json`.
   - **Analysis tools used:** Manual source-level graph and control-flow review, Git 2.43.0, ripgrep 16.0.0, numbered listings and Python 3.12.3 for inventory and reference checks. No explicit go-ahead for build or conformance runs was received. No build, staging install, consumer compilation, benchmark or local conformance run. CI execution, results and job durations for this object ID **[MISSING - please supply]**. Check versions and coverage are listed in section 2.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/stacktrail`
   - **Report output path:** `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-26T21-16-40.md`
   - **Scope root (relative to the workdir):** `./libstacktrail-cpp/`
   - **Path convention for findings:** `./path:line` from the workdir or a named target. External specification line references are relative to the workdir at the pinned revision.

## 1. Executive Summary

The two-source C++ library fits its role as a C++17 interface to a platform-dependent C unwinder. Address-only capture, allocator-aware storage and delayed exception propagation each serve a documented requirement. The public header carries most of the template and consumer-facing code, while the platform-specific readers stay behind five C operations. The clearest structural cost is in formatting a lookup miss, where two layers independently request the same symbol. The installed package has a coherent version-selection policy, though its generated header omits the pre-1.0 qualification. No evidence warrants a new library boundary, a replacement ABI or a rewrite.

**Test verdict.** Entry values and demangling are easy to isolate. Resolution and numbering of real frames depend more heavily on the host. The suite deliberately favors integration, with one narrow unit executable, one mixed executable and four public consumer variants in a static build. This fits an unwinding library. CI runtime and link time are **not assessable**.

- Both output paths cross the live resolver even when testing how a missing location should be printed (finding 1).
- All three basics variants link an extra thread target, leaving the minimal documented consumer link unrepresented by these functional targets (finding 3).
- A C++17 installed-consumer result for this commit remains open (question 4).

## 2. Problem baseline & methodology

### Scope, scale and design intent

The initial inventory covered all 18 tracked files in scope, the CMake and include edges, the normal capture path and the failed append path. Section 4 records the ranking used for the detailed review. All nine units scored 4 or 5 and all eight other technical inputs were read in full. The 17 technical files contain 1,931 lines including comments, counted by file from the Git inventory. Of those, 1,008 belong to production headers, template inputs and sources, 523 to the four test sources and 400 to build files, documentation and profiles. Earlier review verdicts were excluded.

| Force | Evidence and consequence |
|---|---|
| Capture often and resolve selectively | `./docs/usage.md:185–189` names profilers and allocation trackers. `./docs/decisions/0004-library-for-cpp.md:18–26` requires address-only capture and a common state. The code need not load debug information to store an address. |
| C++17 access to a C++23-shaped interface | `./libstacktrail-cpp/README.md:3–4` and `./docs/decisions/0004-library-for-cpp.md:7–27` identify consumers unable to use the standard facility. This requirement remains active in both the exported feature and the test matrix. |
| Inline functions, symbols and report consumers | `./docs/decisions/0004-library-for-cpp.md:33–45` and `./libstacktrail-cpp/tests/basics/driver.cpp:110–135` require ordered, numbered output readable by other programs. A single address can yield several lines. |
| Operational limits | `./docs/usage.md:478–484` explicitly allows allocation, directs signal-handler capture to C and advises one frame lookup for combined fields. No numerical latency, memory, throughput, binary-size, real-time, compile-time or regulatory limits were found in the four ADRs, usage guide or package documentation. The reserve of 32 at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:379–390` is a heuristic. No measured optimum is assumed. |
| Scale and maturity | The package history through HEAD contains three commits by one author, counted with Git restricted to `./libstacktrail-cpp/`. Team size, production volume and deployed consumers are unknown. `./docs/decisions/0003-rename-to-stacktrail.md:20–33` describes medium and large host projects with other dependencies. `./.github/workflows/release.yml:96–109` configures reproducible source archives. These facts establish intent and automation only. |

All four decisions were read at the repository revision above. The status lines mark them accepted. No later supersession of the C++ decision appears in `./docs/decisions/`.

| Decision | Architectural scope and comparison |
|---|---|
| 0001, 2026-12-24 | Workspace package rules, pin and exceptions at `./docs/decisions/0001-adopt-cmake-canonical.md:19–25` and `./docs/decisions/0001-adopt-cmake-canonical.md:32–43`. C++17, namespace and lower-case types are explicit decisions. The original naming decision was amended by 0003. |
| 0002, 2026-12-26 | `./docs/decisions/0002-platforms-and-consumers.md:14–22` favors static distribution and requires rebuilding. C99 applies to users of the C package. The C++ build explicitly adopts the shared ABI limitation. |
| 0003, 2026-12-26 | `./docs/decisions/0003-rename-to-stacktrail.md:37–55` separates link and installation identities from the upstream library. C++ goes through the renamed export and public C functions. |
| 0004, 2026-12-26 | `./docs/decisions/0004-library-for-cpp.md:14–39` defines the package split, synchronous C callback boundary, deferred symbolization, runtime demangling and version maturity. The source follows that division. |

The adopted specification provides concrete checks on the design. LAY-4 separates installed and private headers. CMK-8/9/13/14/15 and DEP-7/11 govern visibility, file sets, discovery and export. TEST-1 through TEST-4 explain the standalone drivers and static unit policy. Sources at the pinned revision are `./../cmake-canonical/docs/spec/layout.md:69–76`, `./../cmake-canonical/docs/spec/cmake.md:93–121`, `./../cmake-canonical/docs/spec/cmake.md:159–167`, `./../cmake-canonical/docs/spec/cmake.md:235–258`, `./../cmake-canonical/docs/spec/dependencies.md:77–88`, `./../cmake-canonical/docs/spec/dependencies.md:121–128` and `./../cmake-canonical/docs/spec/testing.md:7–56`.

### Supported builds and consumers

The version inventory in `./docs/TOOLSET.md:8–30` and `./docs/TOOLSET.md:61–66` covers the project over multiple runs. Job definitions are at `./.github/workflows/build.yml:118–128`, `./.github/workflows/build.yml:193–206` and `./.github/workflows/build.yml:241–332`. The standard library pairings below are **assumptions** where the job uses a compiler default. The matrix does not certify every Cartesian combination.

| Group | Documented compilers and hosts | Expected standard library |
|---|---|---|
| U | Ubuntu 24.04 x86-64 GCC 13.3.0 and 14.2.0, Clang 18.1.3 and 20.1.2. Additional GCC jobs for i386 and arm64. | Matching libstdc++ 13/14 for GCC, selected host libstdc++ for Clang |
| A | Alpine 3.23.8 x86-64 and i386 GCC 15.2.0 | libstdc++ 15 |
| W | MSYS2 UCRT64 x86-64 GCC 16.2.0, CLANGARM64 Clang 23.1.7 | libstdc++ 16 and libc++ respectively |
| M | macOS 15 arm64 Apple Clang 17.0.0, Xcode 16.4 | Apple libc++ |

| Target | Modes and distribution |
|---|---|
| `libstacktrail-cpp` | U/A/W/M, public minimum C++17. Static and shared configurations are explicit on U with GCC 13. Separate shared coverage on all other hosts is unverified. |
| Installed `stacktrail::stacktrail-cpp` and public headers | U/A/W/M consumer baseline C++17 and later. Match the library's standard library family even if compilers differ. C++20 features depend on feature macros at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:26–34`. |
| `libstacktrail-cpp.demangle.test` and `libstacktrail-cpp.stacktrace.test` | U/A/W/M when built statically with tests, C++17 minimum inherited from the library. |
| `libstacktrail-cpp-tests.basics.cxx17`, `.cxx20`, `.cxx23` | U/A/W/M, requested modes 17, 20 and 23 respectively. The same driver uses conditional checks at `./libstacktrail-cpp/tests/basics/driver.cpp:151–173`. |
| `libstacktrail-cpp-tests.threads` | U/A/W/M, requested C++17. Dedicated Linux ThreadSanitizer selection at `./.github/workflows/build.yml:197–201`. |
| `libstacktrail-cpp_api_docs` | Optional Doxygen 1.9.8 or newer at `./libstacktrail-cpp/cmake/libstacktrail-cpp-api-docs.cmake:13`. No separate C++ executable. |

Target sources are `./libstacktrail-cpp/CMakeLists.txt:76–126` and `./libstacktrail-cpp/tests/CMakeLists.txt:29–55`. The latter requires the selected standard and disables extensions. Presets disable C++ extensions at `./CMakePresets.policy.json:17–21`. No package or preset disables exceptions or RTTI. No supported freestanding target was identified. MSVC is excluded in `./libstacktrail-cpp/README.md:29`. **Minimal installed consumer compile check** was not run. Actual language mode, link line and result are unknown. Source compatibility in the lowest promised mode is unverified.

### Physical structure, consumers and compatibility

**Target graph.** The workspace enables tests and adds C before C++ at `./CMakeLists.txt:17–27`. The library resolves the existing C export or discovers its installed version at `./libstacktrail-cpp/CMakeLists.txt:31–34`. Its sole declared production link is private to `stacktrail::stacktrail` at line 98. That target builds the platform implementation and exports its package independently at `./libstacktrail/CMakeLists.txt:106–114`, `./libstacktrail/CMakeLists.txt:185–189` and `./libstacktrail/CMakeLists.txt:197–212`. No reverse production link was found. The two static-only units point to the C++ library. Four functional targets point to its export and to `Threads::Threads`. No closed target path appears in either declared variant. These are source-level edges, without a generated graph or archive extraction map.

**Include graph.** The following counts are direct textual inclusions grouped by source path, then by declared compile action. A repeated driver counts only once in the first column. The static test-enabled model has two production, two unit and four functional actions. Shared omits the two unit actions. Counts follow the source lists at `./libstacktrail-cpp/CMakeLists.txt:76–92`, `./libstacktrail-cpp/CMakeLists.txt:103–126` and `./libstacktrail-cpp/tests/CMakeLists.txt:29–55`.

| Header | Distinct sources | Static actions | Shared actions | Direct users |
|---|---:|---:|---:|---|
| Public stack trace header | 4/6 | 6/8 | 5/6 | Implementation and its unit test, basics in three modes, threads |
| Private demangler header | 3/6 | 3/8 | 2/6 | Both production sources and demangler unit test |
| Generated version header | 1/6 | 3/8 | 3/6 | Basics |
| C API and generated C capabilities, each | 1/6 | 1/8 | 1/6 | Stack trace implementation only |

The relevant edges are at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:5–10`, `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:5–12`, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:5`, `./libstacktrail-cpp/libstacktrail-cpp/demangle.test.cpp:5`, `./libstacktrail-cpp/tests/basics/driver.cpp:5–7` and `./libstacktrail-cpp/tests/threads/driver.cpp:5`. The public header adds the generated export header transitively, standard headers and optional feature headers at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:10–34`. The private declaration only includes the string header at `./libstacktrail-cpp/libstacktrail-cpp/private/demangle.hpp:7`. No package-local include cycle was found in the authored inputs. Generated transitive edges were not inspected.

Of 1,008 production input lines, 634 are in the main header, 15 in the private header, 21 in the version template and 338 in compiled sources. The public file includes documentation, mutually exclusive comparison families and templates. File size and inclusion counts establish reach only. Parsing time, instantiated code, inlining, linker folding and final binary size remain unmeasured. No PCH, unity policy, module file set or module declaration appeared in the scoped sources and build scripts. The import search is preliminary. No compiler dependency scan was available to resolve implicit imports or build order.

**Installed interface.** The generated and authored public file sets are installed, while the private declaration stays in the source tree (`./libstacktrail-cpp/CMakeLists.txt:70–92` and `./libstacktrail-cpp/CMakeLists.txt:133–150`). A static consumer needs the C definitions at final link. The package config looks up the C package for both variants at `./libstacktrail-cpp/cmake/libstacktrail-cpp-config.cmake.in:7–13`. Joint installation is documented at `./libstacktrail-cpp/README.md:35–52`. The extra discovery for shared consumers is consistent with that model. There is no documented independent deployment of the C++ development package with just a C runtime. Shared loading uses relative search paths on macOS and Unix at `./libstacktrail-cpp/CMakeLists.txt:62–68`.

| Known consumer | What its code depends on | Scope of conclusion |
|---|---|---|
| C++ implementation consuming C | Opaque state pointer, threaded flag, callback conventions, generated support macro and calls to create state, unwind, resolve frames, resolve symbols and locate a module. See `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:55–58`, lines 104–125, 229–236, 243–257 and 296. | No direct C state layout or private C header use. The C library has its own rebuild policy. |
| Basics executable as an installed-consumer model | Three trace values embedded at `./libstacktrail-cpp/tests/basics/driver.cpp:26–30`, inline container operations, entry representation, frame vector contents, module result, strings and output calls at lines 82–148. | Consumers compile vector storage and field access into their code. Frame member offsets, alignment, allocator representation and standard library ABI can matter as well as names. No virtual interface appears in these types. |
| Threads driver and basics | Inline capture calls the exported `details::capture`. Trace text calls `details::to_lines`. See `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:189–206`, lines 246–284 and 510–517, and `./libstacktrail-cpp/tests/threads/driver.cpp:23–28`. | These are real link dependencies of template users even though the documentation filter at `./libstacktrail-cpp/cmake/libstacktrail-cpp-api-docs.cmake:26–29` omits the details namespace. |

No shipped external executable, old library image or ABI baseline was supplied. The table traces dependencies of available consumer sources. It makes no claim about symbols retained in a shipped binary. The version file uses same-minor selection during 0.x, then same-major selection. Shared ABI continuity is expressly excluded (`./libstacktrail-cpp/CMakeLists.txt:36–46` and lines 143–148). Requiring a stable object layout, opaque handles or a pimpl would add design constraints without a demonstrated beneficiary.

**Data.** The text contract concerns frame order, fields and numbering. The package returns file-relative addresses for later resolution. `./docs/usage.md:227–252` requires the same build of the file. The caller chooses how to store the pair. No versioned reader, IPC schema or rollback promise was found in the public header or guide. A change to the text convention could affect readers, but no cross-version parser was available for assessment.

### Runtime responsibilities and proportionality

1. **Capture.** The consumer at `./libstacktrail-cpp/tests/basics/driver.cpp:36–41` requests three traces. Each overload constructs its allocator-owned vector and enters one compiled capture function directly (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:241–284`). The fixed two-frame adjustment at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:241–257` explains both the repeated bodies and the no-inline constraint. The generic C unwinder adds its own frame, calls back synchronously and stops on a nonzero result at `./libstacktrail/libstacktrail/simple.c:52–68` and lines 73–95. The local request owns the remaining-depth counter. The callback borrows the trace while the call is active and appends addresses through the allocator-specific function at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:384–397`.
2. **Resolution and output.** A trace's string conversion owns the output and running line number. Each entry passes through the compiled renderer at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:260–275`. Frame resolution uses the public C lookup, copies callback data and delegates names to the runtime demangler at `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:18–37`. Its temporary owns the runtime buffer until the string is copied. The fallback path can consult both symbol and module data. The caller retains stream and output ownership.
3. **Failed append.** A throwing allocation inside append becomes a false return. The address callback records failure and stops C unwinding (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:192–209`). Capture reports failure and the overload clears the partial sequence before returning. A depth stop leaves the failure flag clear. This separation is exercised by the failing allocator at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:156–169`.
4. **Lookup failure.** Frame, symbol and module callbacks retain exceptions in local result objects, then rethrow on the C++ side after the C call returns (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:29–39`, lines 61–131, 140–155 and 229–236). Backend diagnostics separately reach an atomic function pointer. A normal miss may leave an empty result. The borrowed diagnostic text lasts for the call according to `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:537–552`.
5. **Lifetime.** State creation is lazy and uses the threaded flag. The cached pointer, including a possible null result, lives in the implementation at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:41–59`. The C contract explicitly retains live-program state for the program lifetime at `./libstacktrail/libstacktrail/stacktrail.h:105–125`. Only file-only states support release. No production worker thread, queue, background I/O or pending work needs a separate shutdown protocol. The test owns and joins its own workers at `./libstacktrail-cpp/tests/threads/driver.cpp:33–40`.

**What the complexity buys.** The vector wrapper controls how traces are created and exposes only read access to entries. Both the standard allocator alias and a stateful failure-injecting allocator have real call sites (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:209–239`, lines 315–401 and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:33–61`, lines 117–153). The erased append callback keeps unwinding out of each allocator specialization. The exception holder serves three concrete result types. Conditional comparisons and formatters preserve C++17 access. The C printer captures the current stack and writes to a C stream at `./libstacktrail/libstacktrail/print.c:145–162`, whereas C++ must also render previously stored addresses. Separate string construction is therefore justified. No expired platform workaround or unused production framework was identified within this scope.

### Architecture enforcement

| Mechanism and version | Configured scope and source | Executed in CI for this SHA | Result |
|---|---|---|---|
| Repository layout checker, scripts at reviewed SHA | Package shape, paths, workspace and platform restrictions in `./.github/scripts/check-layout.cmake:5–62`, discovery in `./.github/scripts/layout.cmake`, workflow at `./.github/workflows/build.yml:435–472` | Unknown | Unknown |
| Standalone builds, GCC 13, CMake version per job unknown | Static and shared install, separate functional consumer projects at `./.github/workflows/build.yml:508–543` and `./.github/scripts/standalone-build.sh:85–119` | Unknown | Unknown |
| clang-tidy 20, local package 20.1.2 | `misc-*` family and header filter at `./.clang-tidy:10–34`, inherited in `./libstacktrail-cpp/.clang-tidy:7–11`. Build or selected PR paths at `./.github/workflows/build.yml:415–422` and `./.github/scripts/tidy-changed.py:5–60`. The C sibling's include-cleaner exclusion does not carry into this package. | Unknown, including actual check list and coverage of include cycles | Unknown |
| CTest, platform, sanitizer and shared presets | `./.github/workflows/build.yml:168–171`, lines 193–206, 241–332 and 336–427. Preset definitions in `./CMakePresets.policy.json:45–115`. | Unknown | Unknown |

The manual review found no separate target-cycle checker, standalone IWYU gate or commercial architecture tool in these scripts. The layout checker does not trace runtime calls. No green result or blocker is inferred from configuration.

### Test topology and isolation

Counting executables per test-enabled build, the static distribution is **2 registered units and 4 functional targets**. Shared has **0 and 4**. Counting independent driver designs gives two functional scenarios. Three builds of basics share one source. The policy follows TEST-2/3 and `./docs/testing.md:241–251`. Separate installed test builds repeat the four consumer targets. They do not create four new scenarios.

| Executable group | Isolation offered and used | Cost unit and supporting source |
|---|---|---|
| Demangler | Real runtime ABI with fixed strings, no trace or debug state needed. | One static test link and process. The library target is required, extraction of unrelated archive members is unverified. `./libstacktrail-cpp/libstacktrail-cpp/demangle.test.cpp:5–31`. |
| Trace unit | Synthetic handles let tests isolate comparison and hashing. The five helper groups share a process and also use real lookup, stack capture, handler replacement and process-wide replacements of allocation functions. | One static test link and process for all groups. The custom allocator affects individual traces. Global allocation failure is switched on for one lookup. `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:72–119`, lines 156–205 and 210–239. |
| Basics | Real compiler frames, inline functions, module identity, file and line information, formatting and conditional APIs. No public factory constructs a trace of arbitrary resolved frames. Numbering is inside the resolver-driven renderer. | Three links and three processes per build of the suite. Debug information is requested for each executable and macOS also runs a post-build tool. `./libstacktrail-cpp/tests/basics/driver.cpp:26–56`, lines 82–173 and `./libstacktrail-cpp/tests/CMakeLists.txt:37–48`. |
| Threads | Real shared state with concurrent first use. Eight workers perform 50 capture and render iterations each. | One link and process with 400 iterations per complete run per suite. `./libstacktrail-cpp/tests/threads/driver.cpp:13–41`. |

No network service, database, hardware fixture, mock framework or test-only production preprocessor branch was found in the four sources. Real executable and debug-file access follows from the C state contract at `./docs/usage.md:95–109`. Host-dependent lookup is central to this package. The existing seams exercise allocator failure and handler changes without extending the production API. Synthetic source locations cannot be passed directly to the numbering loop at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:260–275`. A separate backend substitute would need to justify its maintenance against the current single basics scenario. No measured times were available for the test jobs.

**Test verdict.** The architecture permits cheap value-level and demangler tests. The suite uses both and spends most executable variants on installed API behavior, an appropriate emphasis for this package. The public output tests depend on resolution and their common link setup is broader than the documented minimum. The evidence supports a local refinement of those boundaries. A separate fake backend has no demonstrated cost advantage. CI time and actual binary footprint remain **not assessable**.

## 3. Statistics

| Severity | Over-engineering | Under-engineering | Contract drift | Total |
|---|---:|---:|---:|---:|
| Critical | 0 | 0 | 0 | 0 |
| High | 0 | 0 | 0 | 0 |
| Medium | 0 | 1 | 0 | 1 |
| Low | 1 | 0 | 1 | 2 |
| **Confirmed** | **1** | **1** | **1** | **3** |

**2 open questions** excluded from the counts. **0 systemic patterns** across independent components. Severity reflects ongoing effort, reach and reversibility. Where timings are absent, costs below are expressed in calls, dependency edges and policy surfaces.

## 4. Unit ranking

| Unit | Score | Rationale | Review depth |
|---|---:|---|---|
| `libstacktrail-cpp`, `stacktrail::stacktrail-cpp`, `./libstacktrail-cpp/CMakeLists.txt` | 5 | In-tree selection, static and shared link interfaces, package installation | full |
| `./libstacktrail-cpp/cmake/libstacktrail-cpp-config.cmake.in` | 5 | Downstream package discovery | full |
| `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp` | 5 | Public entry and frame types, allocator template, comparison, hash and output contracts | full |
| `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp` | 5 | Capture, state, lookup, fallback, formatting and failure ownership | full |
| `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp` | 4 | Allocation seams, global hooks and real unwinding | full |
| `./libstacktrail-cpp/tests/CMakeLists.txt` | 4 | Installed consumer and language matrix | full |
| `./libstacktrail-cpp/tests/basics/driver.cpp` | 4 | Three public consumer targets and frame-sensitive integration | full |
| `./libstacktrail-cpp/tests/threads/driver.cpp` | 4 | Shared state under concurrent first use | full |
| `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp` | 4 | Runtime ABI and allocation ownership | full |
| `./libstacktrail-cpp/libstacktrail-cpp/private/demangle.hpp` | 3 | Internal declaration boundary | full |
| `./libstacktrail-cpp/libstacktrail-cpp/demangle.test.cpp` | 3 | Direct testing of private functionality | full |
| `./libstacktrail-cpp/README.md` | 3 | Consumption and support promises | full |
| `./libstacktrail-cpp/libstacktrail-cpp/version.hpp.in` | 2 | Installed source version information | full |
| `./libstacktrail-cpp/cmake/libstacktrail-cpp-api-docs.cmake` | 2 | Optional documentation target and interface selection | full |
| `./libstacktrail-cpp/docs/libstacktrail-cpp.dox` | 2 | Public usage constraints | full |
| `./libstacktrail-cpp/.clang-tidy` | 2 | Local scope of inherited checks | full |
| `./libstacktrail-cpp/.clang-format` | 1 | Header group conventions | full |
| `./libstacktrail-cpp/LICENSE` | 1 | Distribution input only, license analysis excluded | not reviewed |

## 5. Findings checklist

### 🔴 Critical

No confirmed findings.

### 🟠 High

No confirmed findings.

### 🟡 Medium

- [x] 1. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:128] {Medium} {Confidence: high} {Under-engineering} {Boundaries & Responsibilities}
  - Frame lookup and rendering independently own symbol fallback for the same address.
    - Actual structure: When the frame callback supplies no usable frame, `find_frames` requests a symbol at lines 127–130. It retains only the name in a frame without a file, or returns an empty vector. Both representations make the renderer enter `describe_symbol`, which requests the symbol again at line 182. The first result already held the offset or established absence.
    - Solved problem / justifying force: ADR 0004 at `./docs/decisions/0004-library-for-cpp.md:33–39` calls for readable names and C-style report output. `./libstacktrail/libstacktrail/print.c:122–129` explains why a name alone is insufficient for the offset. The independent public frame query needs a name, while rendering needs both the name and offset. The C++ layer discards information between those decisions.
    - Cost: For a valid entry, initialized state, no usable frame and normally returning lookups, there are two explicit C++ calls to `stacktrail_syminfo` per rendered entry, one extra call when the answer is unchanged. For N such entries in one trace this is N extra calls. Each crosses the C boundary and can repeat a symbol search or diagnostic. No estimate of miss frequency, wall time or binary cost is available.
    - Evidence: The single-entry path runs through lines 279–285, 135–137, 117–132 and 181–188. The trace path starts at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:510–517`, then follows `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:260–269`, lines 225–227 and the same two fallback sites. The sole wrapper at lines 104–112 calls `./libstacktrail/libstacktrail/fileline.c:346–359`. A concrete input is the unmapped address in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:98–106` when the backend returns no name or file. The ELF search is visible at `./libstacktrail/libstacktrail/elf/elf.c:723–751`. This count excludes any lookup within C itself and cases where the original frame already carried a name. Tool evidence: outside the layout check's scope.
    - Proportionate alternative: Give one internal operation responsibility for the fallback result during a single rendering, keeping the offset and distinguishing a completed miss from an unattempted lookup. This trades a small amount of local state for one fewer query without a persistent cache or public type change, but the exact remedy remains open until repeat diagnostics and late module visibility are accounted for under `./docs/usage.md:669–690`.
    - Reversibility: Local to the compiled implementation if existing public calls remain intact. Moderate verification effort because entry and trace text, absent symbols, inline numbering, exceptions and diagnostics are observable.
  - **Result** — **Fixed.** The renderer takes the frames from the debug information only, and looks the symbol up once if there is no line.

### 🟢 Low

- [x] 2. [./libstacktrail-cpp/libstacktrail-cpp/version.hpp.in:15] {Low} {Confidence: high} {Drift} {Version & Data Compatibility}
  - The installed version guide omits the pre-1.0 exception used by the package selector.
    - Actual structure: The generated header describes minor releases as API additions. The 0.x branch of the build explicitly permits a breaking minor release and selects compatibility within one minor series.
    - Solved problem / justifying force: Accepted ADR 0004 at `./docs/decisions/0004-library-for-cpp.md:27` reserves interface changes for this early C++ release. CMK-14 at `./../cmake-canonical/docs/spec/cmake.md:235–248` defines the selector. Both apply at the revisions in the metadata.
    - Cost: At each pre-1.0 minor upgrade, a reader relying on the macro documentation must reconcile it with the package policy. One declaration feeds both the installed header and API reference. No broken consumer or incompatible release is claimed.
    - Evidence: `./libstacktrail-cpp/CMakeLists.txt:36–46` selects the policy, lines 73–74 and 84–88 generate and expose the header, and lines 134–148 install it and the version selector. `./libstacktrail-cpp/cmake/libstacktrail-cpp-api-docs.cmake:51–55` publishes that input. `./libstacktrail-cpp/README.md:31` already warns about 0.1. Tool evidence: semantic agreement is outside the layout check.
    - Proportionate alternative: Qualify the macro documentation with the existing 0.x rule. Keep the version numbers, selector and ABI policy unchanged.
    - Reversibility: Documentation-only with no downstream migration.
  - **Result** — **Fixed.** The comment in `version.hpp.in` now has the rule for 0.x.

- [x] 3. [./libstacktrail-cpp/tests/CMakeLists.txt:32] {Low} {Confidence: high} {Over-engineering} {Testability & Test Architecture}
  - The shared test helper adds the thread target to every basic consumer.
    - Actual structure: The same link list applies to the three language variants and the thread driver. The documented minimal consumer links the C++ export alone.
    - Solved problem / justifying force: The thread driver creates and joins workers at `./libstacktrail-cpp/tests/threads/driver.cpp:33–40`. The basic driver uses no thread API. Review of both drivers, the package targets, ADR 0004 and `./docs/testing.md:241–251` found a reason for three language modes and no requirement to add a thread target to a basic caller.
    - Cost: Three of four functional targets carry an extra direct edge per test build. All installed basics variants therefore exercise a broader link specification than the README. A platform may supply no extra flags. No added library bytes, actual link failure or measured delay are inferred.
    - Evidence: `./libstacktrail-cpp/tests/CMakeLists.txt:19–32` and lines 51–55 apply this dependency to all variants. Compare `./libstacktrail-cpp/README.md:47–52` and `./libstacktrail-cpp/tests/basics/driver.cpp:5–22`. The standalone job reuses the same project at `./.github/scripts/standalone-build.sh:108–118`. Tool evidence: execution unknown.
    - Proportionate alternative: Limit the explicit thread dependency to the worker test, preserving the common helper and all language variants. A small distinction in setup would let basics exercise the documented target alone, subject to verifying actual platform link requirements.
    - Reversibility: Test-local. No production export change is implied. A platform-specific dependency exposed by the narrower test would need separate assessment.
  - **Result** — **Fixed.** Only the test `threads` links `Threads::Threads`.

### ❔ Open questions

- [x] 4. [Target `stacktrail::stacktrail-cpp`] {Potential severity: High} {Open question} {Library & ABI Boundaries}
  - Does a minimal external C++17 consumer compile and link from both installed variants with the documented target alone?
    - Affected unit/scope: Installed headers and export in `./libstacktrail-cpp/CMakeLists.txt:133–148`, dependency lookup in `./libstacktrail-cpp/cmake/libstacktrail-cpp-config.cmake.in:7–13` and the usage contract in `./libstacktrail-cpp/README.md:35–52`.
    - Unresolved premise: The public feature declares a minimum. The available functional project also adds the thread target. No actual installed compiler or linker invocation was available to establish the minimal case. This question is independent of whether the extra target contributes flags.
    - Needed evidence: A staged C and C++ installation for each linkage variant and an external consumer using only package discovery, the public header and the exported target. Record the effective C++17 mode, compiler, standard library, compile and link results and runtime loading for shared use.
    - Potential impact: A failure on a supported combination would impede adoption by the intended C++17 consumers. No failure has been demonstrated.
  - **Result** — **Answered.** Yes, on Ubuntu 24.04 with GCC 13. Since finding 3 is fixed, `basics.cxx17` links only the exported target, and `.github/scripts/standalone-build.sh` built and ran it against an installation, static and shared. Other systems were not checked this way.

- [x] 5. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:544] {Potential severity: Medium} {Open question} {Runtime Responsibility}
  - Who coordinates replacement of an error handler with callbacks already in progress?
    - Affected unit/scope: The application registration contract at lines 537–552, the shared slot at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:41–51` and the exchange at lines 292–294.
    - Unresolved premise: The API accepts a replacement and returns the previous pointer. A callback can have loaded that pointer before replacement. The guide recommends early registration at `./docs/usage.md:476`. It is unclear whether handlers are expected to live for the entire program or can be retired while lookups continue.
    - Needed evidence: The supported application lifetime model and a consumer requirement for concurrent removal, if any. The serial replacement at `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:195–205` and the independent worker test do not establish that contract.
    - Potential impact: Dynamic consumers would need an explicit owner for waiting until earlier callbacks finish. A process-lifetime registration model would leave little reason for extra synchronization.
  - **Result** — **Answered.** Nobody waits for running callbacks. The documentation of `set_error_handler()` now says that the previous handler can still be called for a moment, so both must stay valid.

## 6. Systemic patterns

No independent recurring mismatch was established. The two formatting paths converge on the same pair of fallback decisions. The three basic link edges arise from one helper, and one version comment supplies two documentation surfaces. Each cause is counted once. The repeated capture entry points and test variants serve the frame-depth invariant and language matrix respectively.
