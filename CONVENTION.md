# Conventions

The most important conventions of this workspace on one page. It states
none of them itself: each line sums up rules of the
[specification](https://dirkjink.github.io/cmake-canonical/spec/) and cites their IDs, and where this
page and the specification differ, the specification applies. The reasons
are in the [guide](https://dirkjink.github.io/cmake-canonical/guide/); what checks each rule is in
[enforcement](https://dirkjink.github.io/cmake-canonical/spec/enforcement/). Where this project differs from the
specification, and why:
[decision 0001](docs/decisions/0001-adopt-cmake-canonical.md).

## Layout

```
<workspace>/                  # the root, or workspaces/<name>/: composes, defines no target
├── CMakeLists.txt  CMakePresets.json  CMakePresets.policy.json  vcpkg.json
├── libstacktrail/                 # a package: one library (lib<name>) or one program
│   ├── CMakeLists.txt  .clang-format
│   ├── libstacktrail/             # sources, headers, *.test.c side by side
│   │   ├── private/          # never installed
│   │   └── testing/          # shared by the unit tests
│   ├── cmake/  docs/  tools/
│   └── tests/                # functional tests: a project of their own
├── libstacktrail-cpp/             # the second package, in C++17; needs libstacktrail
├── external/                 # submodules: unwindtrail
├── workspaces/               # nested workspaces, one level deep
└── build/                    # everything a build creates; ignored
```

- Every directory at workspace level is a package or a special directory
  ([LAY-1](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-1)).
- A package holds one library or one program and configures, builds,
  tests and installs on its own ([LAY-2](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-2)).
- Sources and headers live side by side in `<pkg>/<pkg>/`, not in
  `include/` and `src/` ([LAY-3](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-3)); `details/`
  is installed, `private/` never ([LAY-4](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-4)).
- Packages share no CMake code, and no path leaves its directory: no
  `CMAKE_SOURCE_DIR`, no `..`, no `include()` from outside
  ([LAY-5](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-5), [LAY-6](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-6)).
- A workspace only adds its packages and nested workspaces, producers
  before consumers ([LAY-9](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-9) to
  [LAY-11](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-11)).
- A nested workspace has its own presets and manifest and uses only its
  own packages ([LAY-8](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-8),
  [LAY-12](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-12),
  [LAY-13](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-13)).

## CMake

- `cmake_minimum_required(VERSION 3.28...4.4)`, an in-source guard, then
  `project()` with a `VERSION` ([CMK-1](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-1) to
  [CMK-3](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-3)).
- Only `target_*` commands with `PUBLIC`, `PRIVATE` or `INTERFACE`; no
  directory-wide commands, no `file(GLOB)`, the standard through
  `target_compile_features()` ([CMK-4](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-4) to
  [CMK-6](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-6)).
- Names ([CMK-7](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-7)): package and target
  `libstacktrail`, export `stacktrail::stacktrail`, macros `LIBSTACKTRAIL_*`, test switch
  `LIBSTACKTRAIL_BUILD_TESTS`, unit test `libstacktrail.sort.test` from its
  path.
- Headers go into file sets and are installed only through them; the
  installation with its package configuration is the contract
  ([CMK-9](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-9), [CMK-14](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-14),
  [CMK-15](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-15)).
- A package uses another only by its export name:
  `if(NOT TARGET stacktrail::stacktrail) find_package(libstacktrail … CONFIG REQUIRED) endif()`
  ([CMK-13](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-13)).
- Sources generated from a schema or a language of our own: the input lies
  beside the code in `<pkg>/<pkg>/`, the output below `generated/` in the
  build tree, never checked in; every generated file is declared in
  `OUTPUT` and in the target ([LAY-3](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-3),
  [CMK-19](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-19),
  [CMK-20](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-20)).

## Presets

- Build policy (warnings, `-Werror`, static or shared, sanitizers,
  coverage) lives in presets, never in a `CMakeLists.txt`
  ([PRE-1](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-1)).
- Presets exist only at a workspace root; `CMakePresets.policy.json` is
  the same in every workspace ([PRE-2](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-2),
  [PRE-3](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-3)).
- The presets are `dev`, `shared`, `ci`, `multi`, `tidy`, `asan`, `docs`
  and `fuzz`; `ci`, `docs` and CI treat warnings as errors
  ([PRE-4](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-4),
  [PRE-6](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-6)).
- Personal settings go into `CMakeUserPresets.json`; `VCPKG_ROOT` comes
  from the environment ([PRE-7](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-7),
  [PRE-9](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-9)).

## Code

- `libstacktrail-cpp` is C++17, with types named like those of the standard library
  ([decision 0004](docs/decisions/0004-library-for-cpp.md)). The rest of this section is about
  the C library.
- C17 without compiler extensions; the code needs POSIX and GNU functions
  and asks for them with `_GNU_SOURCE` ([CODE-1](https://dirkjink.github.io/cmake-canonical/spec/code/#code-1), [CODE-2](https://dirkjink.github.io/cmake-canonical/spec/code/#code-2)).
- Files: `.c`, `.h`, `.test.c`, named `lower_case`; headers use
  `#pragma once` and compile on their own
  ([CODE-3](https://dirkjink.github.io/cmake-canonical/spec/code/#code-3) to [CODE-6](https://dirkjink.github.io/cmake-canonical/spec/code/#code-6)).
- Includes always as `<libstacktrail/private/internal.h>`, never with `""`
  ([CODE-9](https://dirkjink.github.io/cmake-canonical/spec/code/#code-9), [CODE-10](https://dirkjink.github.io/cmake-canonical/spec/code/#code-10)).
- clang-format decides the formatting ([CODE-12](https://dirkjink.github.io/cmake-canonical/spec/code/#code-12), [CODE-38](https://dirkjink.github.io/cmake-canonical/spec/code/#code-38)).
- Names: `lower_case`, macros and enumerators `UPPER_CASE`. Public names, and
  functions that several source files share, start with `stacktrail_`, public
  enumerators with `STACKTRAIL_`, new public macros with `LIBSTACKTRAIL_`.
  Shared internal functions are declared in `private/`; what one file uses
  alone is `static` ([CODE-20](https://dirkjink.github.io/cmake-canonical/spec/code/#code-20), [CODE-21](https://dirkjink.github.io/cmake-canonical/spec/code/#code-21),
  [CODE-39](https://dirkjink.github.io/cmake-canonical/spec/code/#code-39), [CODE-40](https://dirkjink.github.io/cmake-canonical/spec/code/#code-40)).
- `NULL` instead of `nullptr`, and `int` for truth values, also in new code
  ([CODE-33](https://dirkjink.github.io/cmake-canonical/spec/code/#code-33)).
- US English; comments say why and use `//`; the public API is documented
  with `///`; a TODO reads `TODO(<issue or phase>): <next action>`
  ([CODE-34](https://dirkjink.github.io/cmake-canonical/spec/code/#code-34) to [CODE-37](https://dirkjink.github.io/cmake-canonical/spec/code/#code-37)).

## Platform code

- Each object file format has a directory: `elf/`, `macho/`, `pecoff/`,
  and `unknown/` for a target without a known one. Each defines
  `stacktrail_initialize()` of `private/internal.h` and has a unit test
  ([PLAT-1](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-1), [PLAT-3](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-3)).
- `LIBSTACKTRAIL_PLATFORM` chooses the directory; `auto`, the default, takes
  the format of the target ([PLAT-2](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-2)). CI
  builds and tests every value on Linux.
- The ways to unwind, to read files and to allocate memory are source files
  of their own (`stacktrail.c`, `mmapio.c`, `mmap.c`, `alloc.c` and others),
  chosen by `libstacktrail/cmake/libstacktrail-configure-checks.cmake`.
- What a system offers is found out by the configure checks and read from
  the generated `private/config.h`.
- Only `libstacktrail/libstacktrail/private/platform_config.h` tests the
  compiler's and the platform's macros; code reads its flags with
  `#if LIBSTACKTRAIL_IS(OS_WINDOWS)`, never with `#ifdef`
  ([PLAT-4](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-4), [PLAT-5](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-5)).
- The header is tested against the target CMake found, and a mistyped
  flag and a missing include do not compile ([PLAT-6](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-6)).

## Tests

- Unit tests are `*.test.c` files next to the code
  ([TEST-1](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-1)); functional tests in `tests/`
  use only the public API and pass against the installation
  ([TEST-3](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-3)).
- No framework, or GoogleTest; no sleeping, no wall-clock time, no network
  ([TEST-5](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-5),
  [TEST-6](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-6)).
- Every test opens with a rationale block
  ([TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7)):

  ```c
  // What is tested: …
  // Success criteria: …
  // Why it matters: …
  ```

- Code that reads outside data has a fuzz target `*.fuzz.c` with a
  corpus, and a failing input found joins the corpus with its fix
  ([TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8),
  [TEST-9](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-9)).

## Quality

- Warnings `-Wall -Wextra -Wpedantic -Wconversion …` are set once in the
  policy file; builds are reproducible ([QA-1](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-1),
  [QA-2](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-2)).
- Every clang-tidy finding is an error; a suppression names its check
  (`NOLINT(<check>)`) and its reason ([QA-3](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-3),
  [QA-5](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-5)).
- Tests pass under AddressSanitizer and UndefinedBehaviorSanitizer, and
  every file passes codespell ([QA-7](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-7),
  [QA-8](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-8)).

## Dependencies

- One vcpkg manifest per workspace, none per package; the registry is
  pinned in `vcpkg-configuration.json` ([DEP-1](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-1),
  [DEP-6](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-6)).
- Prebuilt through `find_package` first, then a git submodule, FetchContent
  last and pinned ([DEP-8](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-8),
  [DEP-10](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-10)).
- Submodules live in `third_party/` or `external/` and are never changed
  there; no third-party code is copied in
  ([DEP-12](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-12),
  [DEP-13](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-13),
  [DEP-19](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-19)).
- A port is changed only through an overlay port
  ([DEP-26](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-26)).

## Repository and release

- `master` changes only through pull requests with passing checks
  ([REPO-4](https://dirkjink.github.io/cmake-canonical/spec/repository/#repo-4)); actions are pinned by commit
  SHA ([REPO-1](https://dirkjink.github.io/cmake-canonical/spec/repository/#repo-1)).
- Linux is the preferred platform; others remain possible
  ([TOOL-2](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-2)).
  [The toolset](docs/TOOLSET.md) lists the versions that were tested.
- A release is the workspace at a tag `vX.Y.Z`, the same version as the
  top-level `project()` and `vcpkg.json`; packages keep versions of their
  own ([REL-1](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-1) to
  [REL-3](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-3)).
- Every file states copyright holder and license, one line per holder
  ([LIC-1](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-1),
  [LIC-2](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-2)); every package installs its
  `LICENSE` ([LIC-4](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-4)); contributions come
  under the project's license ([LIC-6](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-6)).
- Rules are cited by their ID (`CODE-9`), never by a section title
  ([specification](https://dirkjink.github.io/cmake-canonical/spec/#rule-ids)).

What to run before a pull request: [CONTRIBUTING.md](CONTRIBUTING.md).
