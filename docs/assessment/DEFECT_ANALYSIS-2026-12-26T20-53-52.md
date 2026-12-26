# Code & Defect Analysis: libstacktrail-cpp

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/stacktrail.git`
   - **Commit (full object ID, SHA-1 object format):** `49a82b9ad739e4c22052f91586b2c604fe1149b4`
   - **Reference (branch/tag):** `refs/heads/docs/cpp-readme` / no tag on HEAD, package version 0.1.0
   - **Working tree:** clean. Before the report was created, no changed or untracked files in the scope according to `git status --short --untracked-files=all`. As of 2026-12-26, 20:53:52 CET.
2. Scope of the analysis
   - **Included:** `./libstacktrail-cpp/` with production code, public and internal header, templates, build, packaging and test logic, and API documentation.
   - **Excluded:** `./libstacktrail-cpp/LICENSE`, generated files under `./build/`, the separate analysis of `./libstacktrail/`, `./.github/` and the rest of the workspace. Relevant C call paths, project rules and CI configuration serve as context.
   - **Test-scope variant:** (a) – the two unit test files under `./libstacktrail-cpp/libstacktrail-cpp/` and both functional test drivers under `./libstacktrail-cpp/tests/` are subjects of the review in their own right.
3. Analysis environment & tools
   - **Target environment:** Ubuntu 24.04.5 LTS, x86-64 Linux, ELF, System V AMD64, LP64, Itanium C++ ABI, glibc 2.39. Local reference GCC/G++ 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2), libstdc++-13-dev 13.3.0-6ubuntu2~24.04.2 (`__GLIBCXX__=20240904`), libstdc++6 14.2.0-4ubuntu2~24.04.2. Clang 20.1.2 also installed. C++17 as the minimum, functional tests C++17/20/23.
   - **Build system:** CMake 4.5.1, Ninja 1.11.1. Presets with vcpkg (tool version according to `./docs/TOOLSET.md:52` of 2026-11-30, registry `0e54c56a29db185d784a3afeb864b8ca822c1866` according to `./vcpkg-configuration.json`, no ports in `./vcpkg.json`). In the workspace, the C package comes from the neighboring target.
   - **Analyzed build configuration:** Static analysis for `ci` (Release, static) and, for comparison, `dev`, `shared`, `asan`. For GCC, `-O3 -DNDEBUG` is to be expected in Release, and `-g` without requested optimization in Debug. The sources are `./CMakePresets.policy.json:12–117`, `./libstacktrail-cpp/CMakeLists.txt:49–110`, `./libstacktrail-cpp/tests/CMakeLists.txt:29–55` and the local GNU defaults of CMake 4.5.1. Effective build commands and any differing flags of the shipped consumer **[MISSING - please supply]**.
   - **Analysis tools used:** Manual path analysis, Git, ripgrep, numbered source texts, local toolchain headers and comparison with the language and ABI rules linked below. No local compilation or test execution.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/stacktrail`
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-26T20-53-52.md`
   - **Scope root (relative to the workdir):** `./libstacktrail-cpp/`
   - **Path convention for finding locations:** `./path:line` relative to the workdir, for example `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56`.

## 1. Executive Summary

The greatest risk lies in the first access under lack of memory. If the registered error handler itself calls `current()` once, it can re-enter the ongoing initialization of the same local static variable. This is undefined behavior on a rare error path. Even without re-entry, a single failed state creation can leave all later captures of this library instance empty. In name resolution, moreover, memory errors of the demangler are passed on as supposedly ordinary symbol names. For applications with polymorphic allocators, the documented migration by merely changing header and namespace fails because of the missing alias. For the normal capture path with the default allocator, the static review yielded no critical finding.

**Test verdict, variant (a).** Two unit test programs and four functional test targets from two drivers put the emphasis on integration with the real unwinder and the debug data. The comparisons for skip, depth and inline frames are meaningful and remain active under `NDEBUG`. Allocator errors can be triggered in isolation, whereas the first creation of the C state needs a fresh process and a controlled error source. Release and sanitizer runs are configured; a result for this commit is not evidenced.

- A false negative report from `is_supported()` can skip central checks and still yield green tests.
- The thread test checks a file name; the text test lets a wrong line assignment pass.
- The errors before the first successful access and after a partially completed capture are not specifically covered.

## 2. Scope and methodology

### Review depth and limits

17 of 18 tracked files read in full, including all nine files with score 4 or 5. The 1,931 lines read include tests, CMake and documentation. The license text was left out. The assessment follows the risk of the files from 5 to 1. For each suspicion, the entry point, input range, lifetime, concurrency, error return and counterexamples were checked. The classification is based on impact and reachability. The concrete sequences in section 5 are static execution sketches. For phase 3 there was no explicit approval for local build or test artifacts.

The independently installable library `libstacktrail-cpp` exports `stacktrail::stacktrail-cpp` as a static or dynamic target. It links privately against `stacktrail::stacktrail` from version 1.0. The package import resolves this dependency again. The public header contains templates and inline functions. In addition there are two translation units, a private header and generated export and version headers. No C++ modules. The optional target `libstacktrail-cpp_api_docs` was checked on the basis of its definition. The test programs are the only `main` entry points of its own.

- **Capture.** The three `current()` overloads pass the local trace to the unwinder through a synchronous callback chain. The library's own two frames are taken into account when computing `skip`. The C side saturates the additional step at `INT_MAX` in `./libstacktrail/libstacktrail/simple.c:84`. The value `UINTPTR_MAX` ends the capture. A failed capture discards entries already collected.
- **Lifetime and concurrency.** The C state kept per library instance is intentional (`./docs/decisions/0004-library-for-cpp.md:18–19`, `./libstacktrail/libstacktrail/stacktrail.h:105–109`). The atomic function pointer and the flag `STACKTRAIL_FLAG_THREADED` allow parallel use. Replacing the pointer does not wait for running handlers. The library starts no threads of its own. There are no coroutines or event loops. Signal handlers are excluded according to `./libstacktrail-cpp/README.md:30`.
- **Resolution and ownership.** C callbacks copy borrowed names into their own strings. A smart pointer releases the ABI buffer through `free`. Three kinds of result objects preserve C++ exceptions until the return from C. Error codes of the backend reach the user through a separate channel. The backend reads modules, symbols and debug data. The C++ layer delivers values, text or stream output. There is no persistence of its own. No message processing or network access.
- **Delimitation.** Compared were in particular `./CONVENTION.md:92–94`, `./CONVENTION.md:136–169`, `./docs/usage.md:440–484` and ADR 0004. The support of C++17 is an explicit decision. A swap with unequal, non-propagating allocators was not counted as a permitted standard case. For [allocator-aware stacktraces](https://timsong-cpp.github.io/cppwp/n4950/stacktrace.basic), the [preconditions for container swap](https://eel.is/c++draft/container.requirements.general#65) apply. The unit test swaps two objects with the same allocator ID 2 (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:140–152`).

### Build and check instrumentation

No compilation database, no CMake cache and no run logs for the examined state were found in the workspace. The following values describe the configuration. The release pipeline produces a source archive (`./.github/workflows/release.yml:101–112`). A uniform binary build of all users cannot be derived from it.

| Area | Configuration and limits of the statement |
|---|---|
| GCC reference | `cxx_std_17` as the lower bound of the library and unit tests, without GNU extensions in the presets. Functional tests explicitly request C++17, 20 and 23 for `basics`, C++17 for `threads`, all with `-g`. `__cpp_lib_three_way_comparison` and `__cpp_lib_format` enable the newer parts. The local libstdc++-13 headers carry 201907L and 202110L when the C++20 conditions are met. The actual language switch per translation unit remains open. |
| Release | Static, `LIBSTACKTRAIL_CPP_STATIC_DEFINE`, hidden symbols with explicit exports, `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Wvla`, `-ffile-prefix-map` and warnings as errors. No LTO or sanitizer in the preset `ci`. Exceptions and RTTI active by GCC default, no setting for `-ffast-math`, `-fno-strict-aliasing`, `-fwrapv`, `_GLIBCXX_ASSERTIONS`, `_GLIBCXX_DEBUG` or `_FORTIFY_SOURCE`. Expected `_GLIBCXX_USE_CXX11_ABI=1`. Effective hardening by the distribution or consumers unknown. |
| Further variants | Debug static and shared, only functional tests in the shared build. Multi-config for Debug and Release. Separate jobs for `-O0`, `-O2` and `-O3 -flto=auto` according to `./.github/workflows/build.yml:193–206`. No separate evidence for Clang, libc++, musl, macOS, Windows, i386, ARM, LTO, installed packages or actual ABI combinations. |

| Method | Configured | Execution evidenced for this commit | Result |
|---|---|---|---|
| GCC 13/14, Clang 18/20, CTest | `./.github/workflows/build.yml:122–171`, `./libstacktrail-cpp/CMakeLists.txt:106–126` | No | Unknown |
| clang-tidy 20 | `./.clang-tidy` including bugprone, clang-analyzer, cppcoreguidelines, performance and portability, warnings as errors. Naming rules in `./libstacktrail-cpp/.clang-tidy`, selection in `./.github/workflows/build.yml:412–427` | No | Unknown |
| ASan + UBSan | Debug static, `-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined` in `./CMakePresets.policy.json:105–117`, CI in `./.github/workflows/build.yml:361–427` | No | Unknown |
| TSan | GCC `-O1 -g -fsanitize=thread`, filter covers `libstacktrail-cpp-tests.threads`, see `./.github/workflows/build.yml:201–206` and `./docs/testing.md:428` | No | Unknown |
| Coverage and fuzzing | `docs` with `--coverage -fprofile-update=atomic`. `fuzz` enables libFuzzer for the C package, no separate C++ fuzzing target in `./CMakePresets.json` or `./libstacktrail-cpp/CMakeLists.txt` | No C++ report evidenced | No rate or statement on fuzzing coverage for the C++ layer |

### Risk and test evidence

The search ended after a complete reading of both `*.test.cpp` under `./libstacktrail-cpp/libstacktrail-cpp/`, both `driver.cpp` under `./libstacktrail-cpp/tests/` and the two CMake test registrations. Search terms included `current`, `skip`, `max_depth`, `allocator`, `bad_alloc`, `out_of_memory`, `set_error_handler`, `mmap`, `is_supported`, `demangle`, `frames`, `find_module`, `format`, `pmr` and `driver.cpp`. The table describes assertions in the source text. Unit and functional test programs run as separate processes. Global changes to `operator new` affect only the unit test program.

| Risk path | Test and checked result | Limit |
|---|---|---|
| Capture and limits | `./libstacktrail-cpp/tests/basics/driver.cpp:186–200` checks length, equality of the suffixes and the second entry. `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:195–205` checks large skips, depth zero, handler change and call count. | The counter is aggregated over the three edge cases. |
| Container and allocator | `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:72–154` checks empty and unknown entries, iteration, index bound, hash, copy, comparison, swap and move. | No instance of the PMR alias, no small capacity limit. |
| Lack of memory | `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:156–184` checks an empty trace on immediate allocator failure as well as `bad_alloc` from `frames()` and identical output afterwards. | C state initialized beforehand. No evidence for C or ABI allocation errors or the discarding of an already captured prefix. |
| Names and modules | `./libstacktrail-cpp/libstacktrail-cpp/demangle.test.cpp:14–30` checks one C++ name and four unchanged inputs. `./libstacktrail-cpp/tests/basics/driver.cpp:90–107` checks order and call line, lines 143–148 module path and address not equal to zero. | No independent determination of the file address. |
| Text and newer standards | `./libstacktrail-cpp/tests/basics/driver.cpp:117–135` and `./libstacktrail-cpp/tests/basics/driver.cpp:157–173` compare stream, text, numbers, order and padding. | Conditional on feature macros and a runtime check of the platform. |
| Parallel first access | `./libstacktrail-cpp/tests/threads/driver.cpp:20–41` counts errors over 8 × 50 iterations, checks non-empty traces and, where supported, a file name. | No common start signal, temporal overlap remains dependent on the scheduler. |

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 1 | 2 | 0 | 3 |
| Build/link defect | 0 | 0 | 1 | 0 | 1 |
| Test defect | 0 | 0 | 4 | 0 | 4 |
| Coverage gap | 0 | 0 | 2 | 0 | 2 |
| Maintainability risk | 0 | 0 | 0 | 0 | 0 |
| Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Confirmed** | **0** | **1** | **9** | **0** | **10** |

**1 open question** outside the matrix. **2 systemic patterns** without additional counting as individual findings. Of the ten findings, four concern the product including the consumer build and six concern the tests or their coverage.

## 4. File ranking

| File | Score | Rationale | Review depth |
|---|---:|---|---|
| ./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp | 5 | C callbacks, shared state, error paths and address resolution | full |
| ./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp | 5 | Public templates, allocators, capture, comparisons and formatting | full |
| ./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp | 5 | Lack of memory, global interventions, allocator and API contracts | full |
| ./libstacktrail-cpp/tests/basics/driver.cpp | 5 | End-to-end evidence for call order and symbolization | full |
| ./libstacktrail-cpp/tests/threads/driver.cpp | 5 | Concurrent initialization and resolution | full |
| ./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp | 4 | ABI transition and ownership of the C buffer | full |
| ./libstacktrail-cpp/CMakeLists.txt | 4 | Target definition, visibility, package export, test selection | full |
| ./libstacktrail-cpp/tests/CMakeLists.txt | 4 | Conditions and compiler options of the functional tests | full |
| ./libstacktrail-cpp/libstacktrail-cpp/demangle.test.cpp | 4 | Checks name resolution at the ABI boundary | full |
| ./libstacktrail-cpp/cmake/libstacktrail-cpp-config.cmake.in | 3 | Dependencies of installed programs | full |
| ./libstacktrail-cpp/README.md | 2 | Usage and build commitments | full |
| ./libstacktrail-cpp/cmake/libstacktrail-cpp-api-docs.cmake | 2 | Optional documentation target | full |
| ./libstacktrail-cpp/libstacktrail-cpp/private/demangle.hpp | 2 | Internal function contract | full |
| ./libstacktrail-cpp/libstacktrail-cpp/version.hpp.in | 1 | Version constants | full |
| ./libstacktrail-cpp/docs/libstacktrail-cpp.dox | 1 | API entry point | full |
| ./libstacktrail-cpp/.clang-tidy | 1 | Static check rules | full |
| ./libstacktrail-cpp/.clang-format | 1 | Format rules | full |
| ./libstacktrail-cpp/LICENSE | 1 | License text outside the technical review | not reviewed |

## 5. Findings as a checklist

### 🔴 Critical

No confirmed finding. The re-entry in No. 1 requires an error during the first state creation and a particular handler.

### 🟠 High

- [x] 1. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56] {High} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Recursive first access through the error handler.** Even a handler that captures a trace for the error log just once, on its first call, reaches a static initialization that is still in progress.
    - **Violated contract/invariant:** Recursive entry into the declaration of a local static that is currently being dynamically initialized is undefined, see [C++23 N4950, stmt.dcl paragraph 3](https://timsong-cpp.github.io/cppwp/n4950/stmt.dcl#3). The handler contract in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:537–552` requires `noexcept` and allows calls from arbitrary threads. A restriction against a single renewed capture is not stated there.
    - **Feasible path:** Register a handler, then `current()` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:246–254` → `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:247` → initializer in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56–57` → `./libstacktrail/libstacktrail/state.c:121–124` → `./libstacktrail/libstacktrail/mmap.c:266–270` → `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:46–49` synchronously calls the handler → its `current()` reaches line 56 again before the outer `stacktrail_create_state` returns.
    - **Triggering condition & premises:** Rare. First state creation on Linux with anonymous mmap, a failed page request and a logging `noexcept` handler. One thread is enough, no signal and no endless recursion of the handler needed. The backend selection is in `./libstacktrail/cmake/libstacktrail-configure-checks.cmake:65–86`.
    - **Evidence status:** Static evidence based on the synchronous callback chain. No particular behavior of the runtime library was measured.
    - **Impact:** Undefined behavior in the error path; process termination or a hang during diagnosis are plausible.
  - **Fix strategy:** Record errors of the state creation locally and notify user handlers only after leaving the initializer. Check the single re-entry in a separate process.
  - **Result** — **Fixed.** The state is no longer created in the initializer of a static variable, so a handler may use the library itself. `first_use.test.cpp` does that.

### 🟡 Medium

- [x] 2. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56] {Medium} {Confidence: high} {Runtime defect} {error handling}
  - **A failed creation stays stored for the entire lifetime.** Under lack of memory, the first lookup delivers an empty result. Later captures fail even after the system has recovered.
    - **Violated contract/invariant:** The lookup functions promise `std::bad_alloc` under lack of memory in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:59–62`. `current()` is supposed to capture the caller when memory is sufficient, see `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:241–245`. The C function signals the error with NULL according to `./libstacktrail/libstacktrail/stacktrail.h:114–119`.
    - **Feasible path:** Valid address of the same run through `from_native_handle()` → `frames()` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:225–226` → `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:121–132` → `./libstacktrail/libstacktrail/state.c:121–125` returns NULL after a failed allocation. This initializes the constant pointer normally. The symbol search in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:106–112` also skips the backend. The next capture ends in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:247–250` before the unwinder.
    - **Triggering condition & premises:** A temporary ENOMEM on the very first call is enough. No handler or a handler that returns normally, afterwards sufficient memory again and a working unwinder. The course is then deterministic.
    - **Evidence status:** Static. The return with NULL completes the initialization; only an initializer exited by an exception would be retried automatically, see [N4950, stmt.dcl](https://timsong-cpp.github.io/cppwp/n4950/stmt.dcl#3).
    - **Impact:** The caller cannot distinguish missing symbol information from lack of resources. The entire library instance permanently loses the ability to capture.
  - **Fix strategy:** Permanently publish only a successfully created state. Preserve the error signal up to the C++ entry point and distinguish there between throwing resolution and exception-free capture.
  - **Result** — **Fixed.** Only a state that could be created is kept; otherwise the next call tries again. Until then, lookups throw `std::bad_alloc`, and captures are empty.

- [x] 3. [./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:37] {Medium} {Confidence: high} {Runtime defect} {error handling}
  - **Memory errors of the demangler return the encoded name.** The fallback to the input treats lack of resources in the same way as a syntactically invalid name.
    - **Violated contract/invariant:** `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:59–62` and `./docs/decisions/0004-library-for-cpp.md:37` describe the propagation of lack of memory. The [Itanium C++ ABI, section 3.4](https://itanium-cxx-abi.github.io/cxx-abi/abi.html#demangler) distinguishes status −1 for allocation errors and −2 for invalid names.
    - **Feasible path:** `description()` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:213–215` → `find_frames` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:121–125` → `on_frame` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:72–80` → `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:31–37` returns the original name. The exception store stays empty. The same helper is called in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:97`.
    - **Triggering condition & premises:** Valid symbol with the prefix `_Z`, ABI demangler reports −1. The smaller or later allocations for the original name, file and result vector succeed. Possible with a large expanded name or a temporary shortage. If the C++ allocation also fails, the regular exception path can take effect.
    - **Evidence status:** Static case distinction of the documented ABI status, no dynamic error induction.
    - **Impact:** Undetected incomplete diagnostic result despite the promised exception.
  - **Fix strategy:** Handle the memory status separately and pass it on through the existing exception store. Keep the fallback for invalid names.
  - **Result** — **Fixed.** `demangle()` throws `std::bad_alloc` if the demangler reports a lack of memory.

- [x] 4. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:401] {Medium} {Confidence: high} {Build/link defect} {build & portability}
  - **The C++23 alias for polymorphic allocators is missing.** The change of header and namespace promised in `./libstacktrail-cpp/README.md:26` and `./docs/usage.md:460–467` fails for users of `std::pmr::stacktrace`.
    - **Supported target:** C++23 consumer of `stacktrail::stacktrail-cpp` on x86-64 Linux, as with the target `libstacktrail-cpp-tests.basics.cxx23` in `./libstacktrail-cpp/tests/CMakeLists.txt:51–54`. The existing test program itself does not use this alias.
    - **Configuration:** Static reference case GCC 13.3.0 with libstdc++ 13, `-std=c++23 -O3 -DNDEBUG -g`, according to `./CMakePresets.policy.json:68–79`, `./libstacktrail-cpp/tests/CMakeLists.txt:32–38` and GNU release defaults. The name error is independent of the optimization.
    - **Failing step or violated rule:** The [C++23 synopsis](https://timsong-cpp.github.io/cppwp/n4950/stacktrace#stacktrace.syn) lists the alias in the namespace `std::pmr`. A converted consumer names the type `stacktrail::pmr::stacktrace`. Between `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:36` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:559` only the normal alias at line 401 exists. Without additional declarations in the user program, `pmr` denotes no namespace or type there. The compilation fails according to [N4950, basic.lookup.qual paragraph 1](https://timsong-cpp.github.io/cppwp/n4950/basic.lookup.qual#1).
    - **Evidence status:** Static evidence through the language rule and a complete search for `pmr` in the package. No compiler diagnostic claimed.
    - **Impact:** Affected applications need a manual type adjustment. The library and the existing test targets are not themselves affected by this compilation error.
  - **Fix strategy:** Add the public PMR alias for supported standard libraries and check it with a consumer. If the API is intentionally smaller, make the migration commitment more precise.
  - **Result** — **Fixed.** `stacktrail::pmr::stacktrace` was added, with a test.

- [x] 5. [./libstacktrail-cpp/tests/basics/driver.cpp:202] {Medium} {Confidence: high} {Test defect} {test quality}
  - **The library under test itself decides whether the most important checks take place.** A support report that is accidentally always negative can pass the entire C++ test selection.
    - **Safeguarded behavior:** On native targets with an unwinder, symbol, line and module resolution are intended, see `./libstacktrail/cmake/libstacktrail-configure-checks.cmake:124–131` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:554–557`.
    - **Misleading case:** With an unwinder that works unchanged and an erroneously constant false return value in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:296`, `./libstacktrail-cpp/tests/basics/driver.cpp:202–206` reports success before lookup, text, module and format. `./libstacktrail-cpp/tests/threads/driver.cpp:27–28` accepts any non-empty trace and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:171–173` skips the lookup under lack of memory. No other C++ test condition requires the value true on the reference platform.
    - **Linked finding:** No proven error in the current return value. The case is a mutation test as a thought experiment.
    - **Evidence status:** Static evaluation of the three branches and the remaining tests.
    - **Impact:** A failure of the reported platform support can remain undetected with green tests.
  - **Fix strategy:** For known native and alternative builds, specify the expected support value from the build matrix. Check the reported value before tests are dropped depending on it.
  - **Result** — **Fixed.** The build says what the tests expect (`LIBSTACKTRAIL_CPP_TESTS_SUPPORTED`), and they compare `is_supported()` with that.

- [x] 6. [./libstacktrail-cpp/tests/threads/driver.cpp:28] {Medium} {Confidence: high} {Test defect} {test quality}
  - **A file name counts as evidence of the function name.** The test does not detect lost function names as long as the source file is preserved.
    - **Safeguarded behavior:** According to `./libstacktrail-cpp/tests/threads/driver.cpp:14–19`, every text must name the capturing function, including the parallel first use.
    - **Misleading case:** If the resolution delivers correct files but empty function names in all worker threads, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:170–175` produces lines with `???` and `driver.cpp`. The condition in `./libstacktrail-cpp/tests/threads/driver.cpp:25–30` accepts all 400 outputs. Even a match in a different frame is enough.
    - **Linked finding:** No confirmed concurrent loss of names in the product.
    - **Evidence status:** Static counterexample from the actual text format. TSan does not check the assignment in terms of content.
    - **Impact:** Regressions in the concurrent symbol assignment remain possible despite a successful test.
  - **Fix strategy:** Use a stably named entry point for the worker and check the name in the corresponding frame. Specifically coordinate the first access of the threads.
  - **Result** — **Fixed.** The workers run a function with a name of its own, and the test looks for that name.

- [x] 7. [./libstacktrail-cpp/tests/basics/driver.cpp:134] {Medium} {Confidence: high} {Test defect} {test quality}
  - **The text test accepts the calling function in a later line.** The search from number 2 extends to the end of the entire trace.
    - **Safeguarded behavior:** `./libstacktrail-cpp/tests/basics/driver.cpp:110–116` requires `app::inlined()` in line #1 and `app::outer()` in line #2.
    - **Misleading case:** With correct structured frames, the text formatting outputs #0 correctly, #1 with `app::inlined()`, #2 as an additional foreign line and only #3 with `app::outer()`. The checks in `./libstacktrail-cpp/tests/basics/driver.cpp:122–135` pass. Stream and formatter likewise use the same text generator according to `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:531–535` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:626–629`.
    - **Linked finding:** No confirmed numbering error in the product.
    - **Evidence status:** Static evaluation of the search ranges and comparison sources.
    - **Impact:** Errors in the assignment between line number and function can distort downstream text evaluation and remain unnoticed by this test.
  - **Fix strategy:** Delimit the first three lines individually, and check their order and the respective number and function against independent expectations.
  - **Result** — **Fixed.** The test checks the first three lines one by one.

- [x] 8. [./libstacktrail-cpp/tests/basics/driver.cpp:188] {Medium} {Confidence: high} {Test defect} {test quality}
  - **The tests require real frames even without an unwinder.** The intended fallback of the C library leads to red tests in this configuration.
    - **Safeguarded behavior:** If `_Unwind_Backtrace` is missing, `./libstacktrail/cmake/libstacktrail-configure-checks.cmake:35–48` selects the substitute path. `./libstacktrail/libstacktrail/nounwind.c:29–38` reports an error without an address callback. According to `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:554–556`, capture is only a possibility when support is missing.
    - **Misleading case:** With `nounwind` linked, the result list stays empty as expected. `./libstacktrail-cpp/tests/basics/driver.cpp:188–203` requires three entries before the platform check, `./libstacktrail-cpp/tests/threads/driver.cpp:27` counts every empty list as an error and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:119–122` requires at least two entries. `./libstacktrail-cpp/tests/CMakeLists.txt:51–55` registers both drivers regardless of the unwinder.
    - **Linked finding:** No runtime defect in the fallback. A foreign object format with an existing unwinder is a separate case.
    - **Evidence status:** Static evidence for the alternative C backend. No red run is claimed for the native Linux reference case with an unwinder.
    - **Impact:** The tests report a defect of the capture although the configured backend fulfills its contract.
  - **Fix strategy:** Treat availability of the unwinder and of the symbol resolution separately as test prerequisites. For the substitute path, check the empty result and the error report.
  - **Result** — **Fixed.** With `LIBSTACKTRAIL_CPP_TESTS_SUPPORTED=OFF`, the tests expect no frames. This is the default if `LIBSTACKTRAIL_PLATFORM` selects the format of another system; a build without an unwinder has to set it.

- [x] 9. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56] {Medium} {Confidence: high} {Coverage gap} {test quality}
  - **Lack of memory during the first creation and in the demangler is not produced by the existing error experiment.**
    - **Risk path:** C state and handler in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:46–58`, ABI status in `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:34–37`, see No. 1–3.
    - **Search scope:** Both `*.test.cpp` in `./libstacktrail-cpp/libstacktrail-cpp/` and both drivers in `./libstacktrail-cpp/tests/`, including a search for `out_of_memory`, `bad_alloc`, `set_error_handler`, `mmap`, `malloc` and `demangle`. End at the CMake registrations from section 2.
    - **Result:** No matching test found in the search scope. `check_entry` reaches the initializer before the validity check even with an empty entry (`./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:87`, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:121–122`). In `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:165–183` only the test allocator and later the replaced C++ `operator new` fail. The ABI buffer comes from the C memory management.
    - **Evidence status:** Static comparison of order and allocation sources. The existing cases check a different error channel.
    - **Impact:** A green test for `bad_alloc` proves neither safe first initialization nor the propagation of ABI memory errors.
  - **Fix strategy:** Deliberately make the first C allocation in a fresh process fail and separately check re-entry, exception and subsequent recovery. Trigger the ABI status −1 independently of C++ allocations.
  - **Result** — **Fixed.** `first_use.test.cpp` creates the state without memory, and `demangle.test.cpp` replaces the demangler with one that has none.

- [x] 10. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:280] {Medium} {Confidence: high} {Coverage gap} {test quality}
  - **The discarding of an already partially captured trace is not covered.**
    - **Risk path:** After successful entries, the growth in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:387–393` fails. The report runs through `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:206–208` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:254–257` back to the three cleanup locations in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:251–253`, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:265–267` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:280–282`.
    - **Search scope:** `./libstacktrail-cpp/libstacktrail-cpp/` with `*.test.cpp` as well as `./libstacktrail-cpp/tests/` with all drivers. Checked were `allocate`, `fails`, `current`, `32`, `reserve`, recursion and all registered test cases.
    - **Result:** No matching test found in the search scope. The allocator in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:41–46` fails immediately in line 165. Even without the later clearing, the vector would still be empty in this experiment.
    - **Evidence status:** Static comparison of the allocation times. The current implementation clears the prefix explicitly.
    - **Impact:** The return of an incomplete, seemingly successful trace in the event of a regression would not be detected by the existing test.
  - **Fix strategy:** With a sufficiently deep stack, allow the first memory block and fail only on growth. For each overload, check a completely empty result and correct release.
  - **Result** — **Fixed.** `check_growth()` in `stacktrace.test.cpp` captures a deep stack with an allocator that gives only the first block, for each overload of `current()`.

### 🟢 Low

No separate findings. The assessment contains no pure style preferences.

### ❔ Open questions

- [x] 11. [./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:388] {Potential severity: Medium} {Confidence: high} {Open question} {robustness}
  - **What minimum capacity may an allocator need for short traces?** Even at depth 1, the first capture reserves 32 entries. With a permitted allocator with `max_size() == 8`, this leads according to [N4950, vector.capacity paragraph 5](https://timsong-cpp.github.io/cppwp/n4950/vector.capacity#5) to `length_error`, which is treated as an abort in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:392–393`. The result is empty.
    - **Missing premise:** `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.hpp:271–283` limits the number of results. Whether the same limit should also bound the initial memory requirement is open. [N4950, stacktrace.basic.cons](https://timsong-cpp.github.io/cppwp/n4950/stacktrace.basic#stacktrace.basic.cons) permits an empty result when initialization fails. There is high confidence in the sequence; what is open is the requirement.
    - **Missing evidence:** A documented contract for bounded allocators or an accepted reference test with small capacity, successful unwinding and depth 1.
    - **Potential impact if confirmed:** Programs with small fixed memory budgets permanently get empty traces even when there is room for all desired entries.
  - **Fix strategy:** Clarify the memory commitment. If bounded allocators are to be supported, align the initial reservation with capacity and requested depth and check edge cases.
  - **Result** — **Fixed.** `current()` reserves no more than `max_size()`, so a small allocator is enough for a short trace. Tested in `check_growth()`.

## 6. Systemic patterns

1. **Different paths for memory errors.** Five relevant interfaces in the two production files with the extension `.cpp`. The counting basis is the calls of `stacktrail_create_state`, `stacktrail_pcinfo`, `stacktrail_syminfo`, `stacktrail_module` in `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:56`, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:123`, `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:108` and `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.cpp:233`. In addition there is `__cxa_demangle` in `./libstacktrail-cpp/libstacktrail-cpp/demangle.cpp:36`. The three lookup callbacks save thrown C++ exceptions, while native codes are processed separately. Confirmed cases are No. 1–3, the associated evidence gap is No. 9. A partial C read error alone is, according to `./libstacktrail/libstacktrail/stacktrail.h:43–45`, compatible with a usable result.
2. **Tests switch off checks based on the production code's own report.** Exactly three calls of `is_supported()` in the four test sources, counted over `*.test.cpp` and `driver.cpp` under `./libstacktrail-cpp/`. Locations are `./libstacktrail-cpp/libstacktrail-cpp/stacktrace.test.cpp:171`, `./libstacktrail-cpp/tests/basics/driver.cpp:202` and `./libstacktrail-cpp/tests/threads/driver.cpp:27`. The common impact is bundled in No. 5. No. 8 concerns the independent ability of the backend to deliver addresses at all.
