# 0001: Adopt cmake-canonical

Status: accepted, 2026-12-24

## Context

This fork keeps the original build system and directories on its branches
`upstream-master` and `upstream-fixes`. `master` is the modernized project.
The template is
[cmake-canonical](https://github.com/dirkjink/cmake-canonical): a CMake
workspace of packages after P1204R0, whose
[specification](https://dirkjink.github.io/cmake-canonical/spec/) states
the rules, each with an ID.

## Decision

- `master` starts from the upstream code with the fixes of
  `upstream-fixes`.
- The project follows the template in full, formatting and names included.
  Most upstream changes must therefore be ported by hand.
- Public headers are included as `<libstacktrail/...>` only. There are no
  compatibility headers at the old paths.
- The names of the public functions and types stay as they are. (Changed by
  [decision 0003](0003-rename-to-stacktrail.md): all names have the prefix
  `stacktrail`.)

The migration came in separate commits: files moved without a change of
their content, the build system, formatting (listed in
`.git-blame-ignore-revs`), conventions. So `git log --follow` and
`git blame` still lead to the upstream commits.

The rules are those of the template at commit `d19ff6c` (2026-12-26), which
include the naming rules CODE-39 and CODE-40. Since that commit, the tests of the
layout checker stay in the template; the checker itself is used here.

## Where the project differs from the template

| Rule | Difference | Reason |
| --- | --- | --- |
| CMK-6 | The library requests C17 as `PRIVATE`, not `PUBLIC` | Programs may use C99, see [decision 0002](0002-platforms-and-consumers.md). |
| CMK-7 | The functional test `basics` of `libstacktrail-cpp` has the targets `libstacktrail-cpp-tests.basics.cxx17`, `.cxx20` and `.cxx23` | The same source is built once for each standard, and the names of targets must differ. |
| CODE-1 | C17 instead of C23 | The library is used where compilers are older; the code needs nothing newer. |
| CODE-1, CODE-13, CODE-14 | `libstacktrail-cpp` is C++17, has the namespace `stacktrail` and types in `lower_case` | It has the interface of `std::stacktrace`, for programs that cannot use C++23, see [decision 0004](0004-library-for-cpp.md). |
| CODE-2 | The builtin functions of GCC and Clang have no portable fallback, above all the atomic ones (`__sync_*`, `__atomic_*`) | Only these compilers are supported, see [TOOLSET.md](../TOOLSET.md), and the configuration stops without the atomic ones. Nobody would use or test a fallback. |
| CODE-8 | No tool checks that a file includes what it uses; reviews do | misc-include-cleaner is off (see QA-6): which header is needed depends on the platform, and the check sees one of them. The rule itself applies. |
| CODE-20 | Internal types, enumerators and macros have no common prefix | They are the vocabulary of the upstream code, and never clash with a program when linking. |
| CODE-28 | The move assignment of `stacktrail::basic_stacktrace` is `noexcept` only if the allocator allows it, and the move constructor that takes an allocator never is | `std::stacktrace` is the same. If the allocators differ, a move needs new memory; `noexcept` would end the program when there is none. |
| CODE-29 | The test `threads` of `libstacktrail-cpp` uses `std::thread`, not `std::jthread` | The test is C++17 like the library, and `std::jthread` needs C++20. It joins every thread. |
| CODE-31 | Not checked: writing backtraces, error messages and the output of tests, and steps of cleaning up that change no result, such as closing a file that was only read. Reading files and allocating memory are checked | `stacktrail_print()` returns nothing; its caller can ask `ferror()`. There is no other place to report that an error message could not be written. |
| CODE-33 | No `nullptr`. Truth values are `int`, also in new code, not `bool`; only `libstacktrail/fuzz/regression_main.c` uses `bool` from `<stdbool.h>` | Both keywords need C23 (see CODE-1). The public functions must not change, and the internal ones and the tests follow them, so that the code has one form. `regression_main.c` is a copy from the standard and stays close to it. |
| CODE-39 | `stacktrail.h` is the main header, not `libstacktrail.h`: its names have the prefix `stacktrail_` and no module part. The macros of `stacktrail_supported.h` keep their names (`STACKTRAIL_SUPPORTED`) instead of `LIBSTACKTRAIL_...` | The names differ from those of upstream only in the prefix, so a program can be moved over by replacing it. New public macros follow the rule. |
| CODE-39 | The members of `struct stacktrail_moredata` have the prefix `stacktrail_` | They are public names of upstream with the prefix replaced, see [decision 0003](0003-rename-to-stacktrail.md). Programs that read them would not compile with other names. |
| CODE-40 | Test support in `testing/` is declared there, without a prefix; an object that a test looks up as a symbol, and a function that replaces one of the system, are not `static` | No library contains this code, so its names cannot clash with those of a program. |
| PLAT-1 | Only the object file format has platform directories (`elf/`, `macho/`, `pecoff/`, `unknown/`, chosen by `LIBSTACKTRAIL_PLATFORM`). `libstacktrail/cmake/libstacktrail-configure-checks.cmake` chooses the sources for the unwinder, for reading files and for allocating memory | These vary independently of the format and of each other: Cygwin, for example, has PE/COFF and `mmap`. A directory per combination would repeat them. |
| PLAT-3 | With a directory of another format than the target's, the tests that read their own program do not run, and `STACKTRAIL_SUPPORTED` is 0 | The library then cannot read the program it is part of. The unit test of each directory builds small files of its format instead, so it runs on Linux. |
| TEST-7 | A test that runs a changed copy of a test program has its rationale in the source of that program | The copies differ only in where the debug information is. |
| TEST-8 | The fuzz targets of the DWARF reader and the decompressors call internal functions, and all have an allocator of their own (`testing/fuzz_alloc.c`) | The public API takes files, not buffers; the targets for whole files write each input to a temporary file. The allocator shows whether a freed state leaves memory behind. |
| QA-4 | clang-tidy does not see the code for Windows and macOS: parts of `pecoff/pecoff.c`, `macho/macho.c` and `fileline.c`, the tests `pecoff/pecoff_*.test.c` and `macho/macho_universal.test.c`, and the modules in `testing/` that they load. Nor does it see `testing/foreign_program/` | The preset `tidy` runs on Linux and checks what is compiled there; the program in `foreign_program/` is built by a script for other systems. The compilers of the Windows and macOS jobs check this code with warnings as errors; names and suppressions in it depend on reviews. |
| QA-6 | More clang-tidy checks are off, with the reasons in `libstacktrail/.clang-tidy` | They ask for C++, or do not fit code that reads file formats. |
| LAY-9, DEP-20 | The top-level `CMakeLists.txt` adds the submodule `external/unwindtrail` only if it supports the target and the compiler | Elsewhere the library uses the unwinder of the compiler, see [decision 0005](0005-unwindtrail.md). |
| DEP-15, DEP-23 | The submodule is pinned to a commit of `main`, not of a release tag. The register is in [decision 0005](0005-unwindtrail.md#register) | unwindtrail has no release yet; the submodule moves to one as soon as there is one. The template's specification, where the register belongs, is not part of this repository. |
| QA-9, "Build workflow" | On `master`, the workflows "Build" and "BSD" run at night and not on every push. A night without a new commit skips the jobs that build, test or scan; on Mondays everything runs | A run on `master` takes the runners from open pull requests, which were already checked before the merge. The price: a conflict between two pull requests that pass on their own is found up to a day later. |
| REL-7 | [actions/attest](https://github.com/actions/attest) signs the provenance, not the SLSA generator | The generator was archived in December 2026 and recommends this instead. It is also pinned by commit SHA like every other action. It gives SLSA build level 2; level 3 would need the build in a reusable workflow of its own. |
| Making a release | A pushed tag starts the release workflow, which prepares a draft with all assets. In the template, publishing the release starts it | A release is never public without its assets. It also works with immutable releases, where nothing can be attached to a published one. |
| REPO-4 | The main branch is `master`, not `main` | It is the name of the upstream branch and of the existing one. |
| TOOL-2 | CI also builds for Windows, macOS, i386, arm64 and musl, and runs the test with threads with ThreadSanitizer | The library supports these platforms, and the upstream branches of this fork are tested there. Its threads share a state without a lock. |

The rules themselves are not repeated here: `docs/spec/` and `docs/guide/`
in comments and documents mean the pages of the template. Its check of
these pages (`check-docs.py`) therefore does not run in CI; the script only
lists the pages of the site.

The CI job for macOS does not make the check "Build" fail if GitHub
provides no runner; the run then shows a warning.
