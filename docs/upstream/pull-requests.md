# Open upstream PRs: assessment for this fork

> Copy of [`UPSTREAM-PRS.md`](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/UPSTREAM-PRS.md) from the branch `upstream-fixes`, as of 2026-12-24. It is maintained there. "This branch"
> means `upstream-fixes`, and file names and commands refer to its directory structure. `master` means the
> unmodified upstream state, now on the branch `upstream-master`.

As of 2026-12-24. Source: `ianlancetaylor/libbacktrace`, 25 open PRs.
Base: `master` = `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a`, identical to the current upstream `master`.

## Result

| Recommendation | PRs |
|---|---|
| **Adopt** (12) | #168, #171, #177, #178, #179, #180, #181, #182, #183, #184, #185, #187 |
| **Adopt after changes** (5) | #70, #92, #100, #147, #167 |
| **Extract one part only** (2) | #106, #159 |
| **Do not adopt** (6) | #19, #51, #63, #102, #132, #156 |

The twelve PRs in the first group, together with #70, apply to `master` without conflicts. This combination builds
without warnings and passes `make check` (42 of 42).

## Commits on this branch

The twelve PRs from the "Adopt" group, #70, #147 and #167 are included in the branch `upstream-fixes`. The original author is preserved
in each commit.

| PR | Commit on `upstream-fixes` | Original commit in the PR |
|---|---|---|
| #181 | `607437ac5dd2f07cc4781851a9e5ab57a5ccf01b` | `f5a200838d79336a12768991e68e61d6432f2699` |
| #182 | `ecaf6cfd5d55e90a97aea58f3994a8e08034acbc` | `f99f1708ba65645e72fa65784296e8defc911e08` |
| #183 | `fb16bb9d3849f2d5be1d8e96c32659644ce9fe42` | `37bf1a7262a9b73aa3817bf03a1a4a36ced9088a` |
| #184 | `7c85b891c433f649ac7e038f05e814cefae6cc2c` | `9307231c32dfc9295c17d960024ad9075a7d7865` |
| #185 | `4ee3feb83ae9a3bd5c104c543b87b45ae9fc93d9` | `3d6cef801da7f8f91e9cf1a53c284bd98daab6e3` |
| #187 | `22561f46386271c0f728b5e4241f99e6fc8ed856` | `bbec2305d4063f832b500b1aa5515cf29dad83ab` |
| #177 | `4135505db3b06825f327eadc90c18ed3c68c2dbd` | `d79f2d39e08059f61ee01c00d0a7b26e89cc7138` |
| #178 | `fca74fec2228b30397ef7da33a1098d0d3dc2885` | `566da351148402e3c107c30aa6903ea88d166ade` |
| #179 | `b4440dbebc72269d2d87c486c3d180e66e4e91d7` | `7f8cb152163efc9eccb78c28ca5e0ab328b322cf` |
| #168 | `ae62ae3d0994c3ed507a897806b2eccf9789b85a` | `b89dd7e5e0d38a7e5244005049ba6fe22fc38709` |
| #171 | `26da13346806430304bbfa7cb8693b6357ed93b2`<br>`6d928099f90805faaae8a0e43c0d303f4304936f` | `0610670008ba3331f3693211bbbe0e65cdb2cb7b`<br>`e5a5052c2d276097de16977b78a4a3ff9cd30dd1` |
| #180 | `5086992dfa81d1ea79fd6dc874b369376b640f5b` | `1409a069a4e791ab1719b9f0874e50773c536f00` |
| #70 | `860539d8d9bfd0d108d0927032801ad25a3be914`<br>`ce1cb4dbfc102574ea5b964a59d2ffeba942cff1` | `df606c6f5fef261568471ba111a9333e37583998`<br>– (our follow-up) |
| #167 | `47202eb476d9c45769f5a1ee009fe7b433541038`<br>`791deb82a16a0268791b2a1cde2ea9993a043171` | `0ec32ff4354df040785c73fa19902828f8290c39`<br>– (our follow-up) |
| #147 | `9ade39b3e717f1407cbe9f4f9e9b59d7084c8ef4`<br>`20da80a5ce0dc7d64ad9a13b74e5c84cc1169a04`<br>`9c1f0bce149447183a57db3951a775a936cc4319`<br>`20168e543b822fc60cc0607e010e616e4988e9c4` | `041f309f9798726ceafe9de8902d4b6c241b7797`<br>`ff50f5f869f3331cbf866964350eb694d205855b`<br>`8c232c7dc09fcb8bb21addf44c9b7fab4ff37499`<br>– (our follow-up) |
| #106 (`getpagesize` check only) | `606a9bc89750eced5cf3c8a9e734742ab3ffdb61` | – (own commit, same correction) |

The follow-up to #70 adapts the style and fixes a memory leak in the PR: the file name was not freed when the loop was
detected. The follow-up to #167 keeps the preferred load address if `windows.h` is not available. The CI workflow confirms
#167 on Windows x86-64: five tests that failed before now pass.

The bug in `pecoff.c:976` that is described under #159 is fixed completely in
`5175aea5b291cd8fe32edd982b8dcac52e54cb6f`; see [upstream-fixes.md](upstream-fixes.md).

The follow-up to #147 fixes a bug in the PR: normal programs no longer found symbols of DLLs loaded later. See
[upstream-fixes.md](upstream-fixes.md).

**Not included yet:** #92 and #100 (changes needed first).

**Deferred:** #159, except for the bug fix mentioned above. External debug files for PE/COFF are a new feature, not a bug
fix.

## What was checked

- Descriptions, discussions and diffs of all PRs. Exception: for #19, #106 and #132, the build files were only
  partly read.
- 19 PRs were applied to `master` one at a time, built and tested with `make check` (Ubuntu 24.04, GCC 13.3, x86-64).
  18 pass with 42/42; #100 does not build without regenerated Autotools files.
- The bugs were reproduced independently, with and without the patch, because the test suite does not cover most cases.

**Not checked:** Windows, macOS, VxWorks, big-endian, 32-bit and Clang. On Linux, `pecoff.c` is not built into the
library, so the passing `make check` says nothing about #147, #159 and #167.

## 1. Adopt

| PR | Content | Evidence: before → after |
|---|---|---|
| #183 | Finds the unit in nested address ranges | 100,000 random cases: 22% of addresses not found → 0% |
| #187 | Ignores symbols from sections that are not loaded (LLVM coverage) | Constructed case: 150 of 150 addresses misnamed → all correct |
| #182 | Reads the end of a zlib stream byte by byte | Valid stream rejected → decompressed correctly. Includes a test |
| #181 | Absolute file names in DWARF 5 (Clang) | `/build//var/tmp/abs.c` → `/var/tmp/abs.c` |
| #185 | Function name via a second `abstract_origin` (GCC LTO) | Name `NULL` → `Session` |
| #184 | Skips empty function ranges | Not reproduced independently; the diff is sound. According to the author, it corrects 94 of 11,637 call sites |
| #171 | Sorting with guaranteed O(n log n) | Unfavorable input, 30,000 elements: 0.66 s → 0.004 s. Random data, 1 million: 0.23 s → 0.09 s |
| #168 | Cache for shared abbrev tables | 20,000 units: 0.73 s and 509 MB → 0.05 s and 22 MB |
| #177 | Checks section indexes | SIGSEGV → error message |
| #178 | Checks the size of the build ID note | SIGSEGV → note ignored, lookup works |
| #179 | Checks the file size before `mmap` | SIGBUS → `file too short` |
| #180 | `__builtin_bswap32` only with GCC-compatible compilers | Not testable (big-endian, EDG compiler). Two lines, no effect for GCC and Clang |

Notes:

- **#183** is the largest change, with 157 lines added and 129 removed, but it also brings the greatest benefit for C++
  programs built without optimization. The random cases contain only properly nested ranges. The PR does not include a
  test.
- **#177:** Ian Lance Taylor asked whether the library should handle corrupt files at all, so upstream may reject it.
  Use in crash handlers still speaks for the patch.
- **#187** is still a draft upstream (last changed on 2026-12-23). Check its state before adopting it.
- **#171** costs some time on presorted data (1 million elements: 0.030 s → 0.046 s, measured once).

## 2. Adopt after changes

**#70 – Debuglink points to the file itself.** The bug still exists: if the program and the debug file have the same
name, the search stops at the program itself and there are no symbols. With the patch, the lookup works.
Change needed: adapt the formatting and the `//` comment to the project style.

**#167 – Base address for `backtrace_syminfo` on Windows.** `pecoff.c:857` passes the preferred load address instead of
the actual one, so the symbols do not match under ASLR. The approach is correct.
Change needed: without `windows.h`, `module_handle` is 0, and `image_base` must be kept in that case. Needs a Windows
test.

**#147 – Use inside a Windows DLL.** Fixes a wrong base address and a crash after the DLL is unloaded. The reviewer
accepted both commits in principle.
Changes needed: fall back to `GetModuleHandle (NULL)` if `GetModuleHandleA (filename)` finds nothing; fix the
indentation. Needs a Windows test.

**#92 – pkg-config file.** Useful for packagers and requested several times. No longer applies to `Makefile.am`; the
conflict is small.
Changes needed: regenerate `configure` and `Makefile.in`, preferably with Automake 1.15.1 as before (1.16.5 is
installed). To be decided: the PR introduces version "1.0", but upstream does not assign versions.

**#100 – Configurable debug directories (NixOS, Guix).** Builds after `autoreconf`; the tests were not run in this
variant.
Changes needed:
- The default becomes `$libdir/debug`, which in a default installation is `/usr/local/lib/debug` instead of
  `/usr/lib/debug`. The old default must stay, otherwise debug packages are no longer found.
- `strtok` is not thread-safe and must be replaced.
- The debuglink search still uses the fixed path and should be included.

Only worthwhile if such platforms are relevant to this fork.

## 3. Extract one part only

**#159 – External debug files for PE/COFF.** A new feature; deferred. Do not adopt in this form:
- Status messages such as "Found .gnu_debuglink" go through the error callback, so applications see errors on success.
- If reading the debug file fails, its descriptor is closed twice.
- `.gnu_debugaltlink` is treated as a complete debug file, but it is only a supplement (dwz).

**Extract:** a genuine bug fix that also affects `master`. `pecoff.c:976` has `error_callback = dll_context->data`;
the correct value is `dll_context->error_callback`. Otherwise, if an error occurs while a DLL is being loaded, a data
pointer is called as a function. This line alone is not enough, however: the stored data pointer may already be invalid
when a DLL is loaded later. For the complete solution, see [issues.md](issues.md), issue #175.

**#106 – VxWorks.** Has conflicts and has made no progress since 2024. Do not adopt unless VxWorks is needed.
**Extract:** the fix for the `getpagesize` check (`mmap.c:45`, `mmapio.c:43`). `#ifndef HAVE_DECL_GETPAGESIZE` never
takes effect, because Autoconf always sets the macro to 0 or 1. The correct form is `#if !HAVE_DECL_GETPAGESIZE`.

## 4. Do not adopt

| PR | Reason |
|---|---|
| #63 | Already included: `7409767` (2022-07-07) makes the same change |
| #102 | Superseded by #171: equally fast on random data, but does not fix the worst case and calls `abort()` on incorrect alignment |
| #156 | Defective: the stack counter is never incremented, so gaps are no longer filled. Worse than `master` in the random test (24% instead of 22% not found). #183 also solves the recursion problem |
| #51 | Outdated: `checkout@v2`, retired runners (Ubuntu 18.04 and 20.04), failures on macOS and Windows are tolerated. A workflow of our own is better |
| #19 | CMake, from 2018, open review comments, hard-coded configuration on Windows |
| #132 | CMake, more complete than #19, but 8 failing tests on Windows according to the author |

On CMake: a second build system would have to be updated with every change to `configure.ac`. If CMake is needed, #132
is the better starting point.

## Proposed approach

1. **Wrong or missing results:** #181, #182, #183, #184, #185, #187, plus #70.
2. **Crashes:** #177, #178, #179 and the one-line fix from #159.
3. **Performance and portability:** #168, #171, #180 and the `getpagesize` fix from #106.
4. **Windows:** #147 and #167, only once a Windows test environment is available, such as a CI run with MinGW.
5. **Optional:** #92 and #100.

Implementation notes:

- Use one `git cherry-pick -x` per PR, so that author and origin are preserved.
- If upstream later adopts a PR in a modified form, expect conflicts when syncing. #183 is the most likely case. A
  separate branch for the adopted changes keeps `master` identical to upstream.
- #181, #183, #185 and #187 lack tests. The reproductions from this review can serve as templates.
