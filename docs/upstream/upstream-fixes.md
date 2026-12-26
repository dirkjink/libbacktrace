# Branch `upstream-fixes`

> Copy of [`BRANCH.md`](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/BRANCH.md) from the branch `upstream-fixes`, as of 2026-12-25. It is maintained there. "This branch"
> means `upstream-fixes`, and file names and commands refer to its directory structure.

This branch is permanent. It contains libbacktrace as found in the original repository **plus** reviewed bug fixes that
have not been merged there yet.

**The set of fixes is closed.** Since 2026-12-25, the fixes [listed below](#included-fixes) are all that this branch will
get. New fixes are made only on the branch `master`, the modernized project, so a bug that was fixed only there remains
in this branch.

| | |
|---|---|
| Original repository | <https://github.com/ianlancetaylor/libbacktrace> |
| Starting point | `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a` (2026-09-03) |
| Created | 2026-12-24 |

## Why a separate branch

Upstream is slow to accept changes; some pull requests have been open for years. This branch makes the fixes available
earlier. The branch `upstream-master` is an unmodified copy of the original repository, so it is always clear how this
branch differs:

```sh
git log --no-merges upstream-master..upstream-fixes
git diff upstream-master...upstream-fixes
```

This branch keeps the original build system and directory structure. The modernized project is on `master`; its
[README](https://github.com/dirkjink/libbacktrace/blob/master/README.md) describes all branches of this fork.

## What was included

- Open upstream PRs that have been reviewed and found to be good
- Our own fixes for open upstream issues
- Tests and documentation for these fixes
- The CI workflow that tests this branch

New features unrelated to an upstream PR or issue, pure reformatting and unreviewed changes were left out. The smaller
the difference, the easier it is to stay in sync with upstream.

The reasons for the selection are documented here:

- [pull-requests.md](pull-requests.md): assessment of the open pull requests
- [issues.md](issues.md): assessment of the open issues, with solutions

## Rules

Rules 1 and 2 applied to the fixes while the set was open. Rules 3 to 5 still apply to every change, such as a merge
from upstream; the table then gets the new status of a fix.

1. **One commit per fix.** The message names the upstream PR or issue with its full URL.
2. **Preserve the origin.** Adopt PRs by others with `git cherry-pick -x`, so that the author and the original commit
   remain visible. Adjustments go into a separate commit.
3. **Tested.** `make check` must pass before every commit. Where possible, add a test for the bug.
4. **No rewritten history.** No rebase and no force push, because others may build on this branch.
5. **Maintain the table.** Every fix is listed below. If no upstream issue or PR describes the bug, describe it under
   "Fixes that are not described upstream".

## Continuous integration

The workflow [build.yml](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/.github/workflows/build.yml) builds the library and runs `make check` for every push to this
branch and for pull requests:

| Platform | Known failures |
|---|---|
| Linux x86-64 (GCC, GCC with `-O0`, GCC with LTO, Clang), i386 (GCC), arm64 (GCC) | None |
| macOS arm64 | None |
| Windows x86-64 (MSYS2 UCRT64, GCC) | `btest_gnudebuglink`, `btest_gnudebuglinkfull` (upstream issue #173) |
| Windows arm64 (MSYS2 CLANGARM64, Clang) | `btest_gnudebuglink`, `btest_gnudebuglinkfull` (upstream issue #173) |

The unmodified upstream code has these known failures too, and more on macOS and Windows. The workflow lists them; any other failure makes it fail, and so
does a known failure that no longer occurs. A fix for one of them therefore also removes its entry. The known failures on
Windows are due to a missing feature that is [deferred](#open-and-deferred).

GitHub often has no free macOS runner and cancels that job. The run can then still succeed, but it shows the warning
"macOS was not tested". Before relying on macOS results, check that the macOS job has really run.

## Syncing with upstream

First bring `upstream-master` up to date with upstream, then merge it into this branch:

```sh
git fetch https://github.com/ianlancetaylor/libbacktrace.git master
git switch upstream-master && git merge --ff-only FETCH_HEAD
git switch upstream-fixes && git merge upstream-master
```

If upstream has adopted a fix itself, the upstream version takes precedence in conflicts. The entry in the table then
gets the status "in upstream". Never merge `master` into this branch: it has a different build system and structure.

## Included fixes

As of 2026-12-24. The commit column gives the commits on this branch. Every commit passed `make check` with 42 of 42 on
Ubuntu 24.04 (GCC 13.3, x86-64). The CI workflow tests the state of the branch on further platforms.

| Upstream | Fix | Commit | Status |
|---|---|---|---|
| [PR #181](https://github.com/ianlancetaylor/libbacktrace/pull/181) | Use absolute DWARF 5 file names as they are | `607437ac5dd2f07cc4781851a9e5ab57a5ccf01b` | open upstream |
| [PR #182](https://github.com/ianlancetaylor/libbacktrace/pull/182) | Read the end of a zlib stream byte by byte | `ecaf6cfd5d55e90a97aea58f3994a8e08034acbc` | open upstream |
| [PR #183](https://github.com/ianlancetaylor/libbacktrace/pull/183), issue #155 | Find the unit in nested address ranges | `fb16bb9d3849f2d5be1d8e96c32659644ce9fe42` | open upstream |
| [PR #184](https://github.com/ianlancetaylor/libbacktrace/pull/184), issue #139 | Skip empty function ranges | `7c85b891c433f649ac7e038f05e814cefae6cc2c` | open upstream |
| [PR #185](https://github.com/ianlancetaylor/libbacktrace/pull/185) | Follow a second abstract origin to the function name | `4ee3feb83ae9a3bd5c104c543b87b45ae9fc93d9` | open upstream |
| [PR #187](https://github.com/ianlancetaylor/libbacktrace/pull/187), issue #186 | Ignore symbols from non-allocated sections | `22561f46386271c0f728b5e4241f99e6fc8ed856` | open upstream |
| [PR #177](https://github.com/ianlancetaylor/libbacktrace/pull/177) | Check section header indexes | `4135505db3b06825f327eadc90c18ed3c68c2dbd` | open upstream |
| [PR #178](https://github.com/ianlancetaylor/libbacktrace/pull/178) | Check the size of the build ID note | `fca74fec2228b30397ef7da33a1098d0d3dc2885` | open upstream |
| [PR #179](https://github.com/ianlancetaylor/libbacktrace/pull/179) | Check the file size before `mmap` | `b4440dbebc72269d2d87c486c3d180e66e4e91d7` | open upstream |
| [PR #168](https://github.com/ianlancetaylor/libbacktrace/pull/168) | Cache shared abbrev tables | `ae62ae3d0994c3ed507a897806b2eccf9789b85a` | open upstream |
| [PR #171](https://github.com/ianlancetaylor/libbacktrace/pull/171), issue #170 | Bound the worst case of sorting; swap by machine word | `26da13346806430304bbfa7cb8693b6357ed93b2`<br>`6d928099f90805faaae8a0e43c0d303f4304936f` | open upstream |
| [PR #180](https://github.com/ianlancetaylor/libbacktrace/pull/180) | Use `__builtin_bswap32` only with GCC-compatible compilers | `5086992dfa81d1ea79fd6dc874b369376b640f5b` | open upstream |
| [PR #70](https://github.com/ianlancetaylor/libbacktrace/pull/70) | Do not take a file for its own debug file; follow-up: fix a memory leak in the PR and adapt the style | `860539d8d9bfd0d108d0927032801ad25a3be914`<br>`ce1cb4dbfc102574ea5b964a59d2ffeba942cff1` | open upstream |
| [Issue #149](https://github.com/ianlancetaylor/libbacktrace/issues/149) | Ignore NULL in `backtrace_free` (with test) | `ecd4b24cc4df3e8e198f2e8eceeca136cff20997` | open upstream |
| [Issue #154](https://github.com/ianlancetaylor/libbacktrace/issues/154) | Install test debug files atomically | `2c97083816bd5e5e0fbf29621a02fe38b562f880` | open upstream |
| [Issue #163](https://github.com/ianlancetaylor/libbacktrace/issues/163) | Keep local data symbols in the minidebug tests | `b9226e825b4c7ba7ab44e69cc1d9a412feff69db` | open upstream |
| [Issue #134](https://github.com/ianlancetaylor/libbacktrace/issues/134) | Pass `--sysroot` through when linking | `8c35e3c5e0cd8d766772b65926a4fa9b4ab8d51c` | open upstream |
| [Issue #172](https://github.com/ianlancetaylor/libbacktrace/issues/172) | Fix `make check` on MSYS2 (patch by Bruno Haible from the issue) | `932a79de44559a51a3bc98d60fc5627242580481` | open upstream |
| [Issue #72](https://github.com/ianlancetaylor/libbacktrace/issues/72), [#91](https://github.com/ianlancetaylor/libbacktrace/issues/91) | Make relative directories in the line table absolute (with test) | `b31b7732847f8de7dca494163c1363381c661e7f` | open upstream |
| [Issue #60](https://github.com/ianlancetaylor/libbacktrace/issues/60) | Count inlined functions when skipping frames (with test) | `32d0ce7ccb680f1e247ca0fff42e0685587d6ad9` | open upstream |
| [PR #167](https://github.com/ianlancetaylor/libbacktrace/pull/167), part of issue #173 | Use the actual load address for symbols on Windows; follow-up: keep the preferred address without `windows.h` | `47202eb476d9c45769f5a1ee009fe7b433541038`<br>`791deb82a16a0268791b2a1cde2ea9993a043171` | open upstream |
| Part of [issue #173](https://github.com/ianlancetaylor/libbacktrace/issues/173); cause [not described upstream](#fixes-that-are-not-described-upstream) | Do not clear `fileline_fn` when two threads initialize at once | `50a55956f67a784c936de7e7bee8089ffd9a22d4` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Use a separate error callback for DLL notifications on Windows | `5175aea5b291cd8fe32edd982b8dcac52e54cb6f` | not reported upstream |
| Part of [PR #106](https://github.com/ianlancetaylor/libbacktrace/pull/106) | Fix the check for a missing `getpagesize` declaration | `606a9bc89750eced5cf3c8a9e734742ab3ffdb61` | open upstream |
| [Issue #152](https://github.com/ianlancetaylor/libbacktrace/issues/152) | Keep GCC from cloning functions in the tests with LTO | `2a96f4b84188b48842f1a72f7feb6ce9ce56b12c` | open upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Create a dSYM file for `mdtest` on macOS | `161ac252c7b34102f2a994e71d430c0167fecb29` | not reported upstream |
| [Issue #175](https://github.com/ianlancetaylor/libbacktrace/issues/175) | Set `syminfo_fn` for an unknown executable format | `cdbba4fa9dafb98a0213e7592e25a978ba26f77a` | open upstream |
| [Issue #174](https://github.com/ianlancetaylor/libbacktrace/issues/174), [#175](https://github.com/ianlancetaylor/libbacktrace/issues/175) | Recognize PE/COFF object files for arm64 | `775a311c51eb71e2f122a92b47c3ed0f9cb4f681` | open upstream |
| [PR #147](https://github.com/ianlancetaylor/libbacktrace/pull/147) | Support the use of libbacktrace in a Windows DLL; follow-up: fix finding the module handle | `9ade39b3e717f1407cbe9f4f9e9b59d7084c8ef4`<br>`20da80a5ce0dc7d64ad9a13b74e5c84cc1169a04`<br>`9c1f0bce149447183a57db3951a775a936cc4319`<br>`20168e543b822fc60cc0607e010e616e4988e9c4` | open upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Read zstd streams of less than four bytes correctly (with test) | `77d9d5fa4529e17cd10ab3697800be11dc1f1afe` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject corrupt zstd data (with tests) | `79b4a46ad4f65681a9314bee334e165f97c630d4` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Read large numbers in LZMA data correctly | `d63a775d5bfd4c0696be85f0ca4ca460759d299e` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject corrupt DWARF line tables (with tests) | `1ed62597defb296e1d3f673c6b4d41a4462e7eb4` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject corrupt DWARF offsets and strings (with tests) | `325dda4dfab44416670a4642f9cba209c56f52d4` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Limit the recursion when reading DWARF (with tests) | `537ce116e013d6294eab3a2f6468be3c89c68fc0` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Read the whole first ELF section header | `e49e1cc0f658903eb75f8924389c17e80bf63eb6` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Initialize the string table for PE/COFF and XCOFF; compute the section end in XCOFF in 64 bits | `5bdd8e915a51078cb4f253685ffc0ff3b7a09662` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Keep the memory block if `realloc` fails | `17ac1ec30d4cbbb0f635d222c768c14580d7eb69` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Verify the checksum of `.gnu_debuglink` for every name (with test) | `20cfa560a7a9145863eebaabf8a80545c5d20ad7` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Accept LZMA data with a SHA-256 checksum (with test) | `db94d08667eca2158f59483e392bfd59e7018aef` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject ELF string tables without an end (with tests) | `8066b4869bffb196622d0356c89acb3e8b976fab` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not read a PowerPC64 function descriptor beyond the end of `.opd` (with test) | `12ec33d4237c5a17d69695fe6f07ce3e5ba20937` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Ignore a `.gnu_debugaltlink` name without an end (with test) | `6f2c2a794213bf9b06e2072704750f3436bc9fa9` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Check the range in an ELF file in memory without overflow | `0c58bc69aaaa9fe13c59f514dae70f18c412d150` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject ELF debug sections that cannot be in the file (with tests) | `509b783eede9ceb8f7e47c9163acbb99818cb000` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Check the size of Mach-O load commands (with tests) | `a25552b3d114118dc94c97f811b8fc74d3e42700` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject a Mach-O string table without an end (with test) | `fd9a90e81559fbc8cedc1a7c317ee466bddf2689` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject a PE/COFF string table without an end (with test) | `427b48e693f100f0aee9315011f2626da67ddb6f` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not use a missing PE/COFF string table (with test) | `9009fcbc0f5dbf5b51efbb3ed7330360015a12d6` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not read a PE/COFF section name beyond its end (with test) | `539b68985311d3a49abe227bbd659ac105131606` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject PE/COFF debug sections that cannot be in the file (with test) | `d8ef5a67d050210d709dd1dc39ac1265a33bf3f0` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Find lines in 64-bit XCOFF files on 32-bit hosts (with test) | `07d94a6b9bcb9c0cc6397368a8fdf7eca80c21ef` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not use a missing XCOFF string table (with tests) | `3de87be4ca393f16e571a5beadb7653c8b394c31` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject an XCOFF string table without an end (with test) | `557b5162e441c60520b4f3af6322f6f5d095cde0` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Check that the auxiliary entry of an XCOFF symbol exists (with test) | `4dc1e25ee9045481d972f95c5d7208eb929357d0` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Check the section number of XCOFF functions (with tests) | `f92541993d4ea1210a28f13e7c9d111ae539c068` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Check the line pointer of XCOFF functions without overflow (with test) | `060d5f8c7fe489a14911552e4d173b3adfa3cef6` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Handle XCOFF include files without a name (with test) | `b2f90b614506d87fe353b5bb2a3f7e005de03738` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Reject XCOFF debug sections that cannot be in the file (with tests) | `fe7a808c123ee96fd35a69ddf959112361302e78` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not search in empty XCOFF tables (with test) | `d1a02d749ddc004198942c7bd22b8f446da95c06` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Compute the size of tables in 64 bits (with tests) | `1cadd4bbf620db93eb76035e646ca403f694ca9c` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Do not assume aligned structures in object files (with tests) | `cfe6b72f6e9bfa673204728d8655b149f4c73947` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Accept NULL as the error callback (with test) | `074df5f31866494c66cd63d507c95196cf8628f4` | not reported upstream |
| [not described upstream](#fixes-that-are-not-described-upstream) | Test the 32-bit ELF reader on 64-bit hosts (test suite only) | `a486bf470b810fef40975f5ac902f3ff2ab82918` | not reported upstream |

### Open and deferred

As of 2026-12-24. If these are solved, then only on `master`:

- **[Issue #126](https://github.com/ianlancetaylor/libbacktrace/issues/126) – open:** libbacktrace
  does not find the dSYM file of a macOS app bundle. This stays open for now for lack of resources: a fix has to be tested on macOS, and macOS runners are often not available.
- **Rest of [issue #173](https://github.com/ianlancetaylor/libbacktrace/issues/173) – deferred:** external debug
  files (`.gnu_debuglink`) on Windows, see [PR #159](https://github.com/ianlancetaylor/libbacktrace/pull/159). libbacktrace
  has never supported them for PE/COFF, so we treat this as a new feature, not as a bug. The tests `btest_gnudebuglink` and `btest_gnudebuglinkfull` remain known failures on Windows until then. The bugs
  reported in #173 are fixed.

### Fixes that are not described upstream

As of 2026-12-24, no upstream issue or PR describes the following bugs or their causes.

#### Crash when several threads create the first backtrace

- **Commit:** `50a55956f67a784c936de7e7bee8089ffd9a22d4`
- **Affected:** `pecoff.c` (Windows) and `xcoff.c` (AIX), with a state created for use by several threads. ELF and Mach-O
  are not affected.
- **Symptom:** the program crashes with a jump to address 0 in `backtrace_pcinfo`. Upstream issue #173 only lists the
  failing tests `ttest` and `ttest_alloc`, without the cause.
- **Cause:** a race during the initialization, which happens on the first lookup:
  1. Two threads find that `state->fileline_fn` is NULL, and both read the debug information.
  2. The first thread finishes and stores the lookup function in `state->fileline_fn`.
  3. The second thread sees in `backtrace_initialize` that the pointer is already set, and returns without setting
     `*fileline_fn`. In the caller, `fileline_initialize`, the variable is still NULL.
  4. The caller stores this NULL in `state->fileline_fn`. The next lookup calls it.
- **Fix:** `backtrace_initialize` returns the function that is already set, as `elf.c` and `macho.c` do.
- **Evidence:** on Windows x86-64, `ttest` crashed in 300 of 300 runs before the fix and in none of 300 after it;
  `ttest_alloc` in 100 of 100 and in none of 100. With only one thread, or after a first backtrace in the main thread, it
  did not crash without the fix either. The change in `xcoff.c` has been neither compiled nor tested.
- **Workaround without the fix:** create one backtrace, or call `backtrace_pcinfo` once, before starting other threads.

#### Crash after an error while a DLL is loaded

- **Commit:** `5175aea5b291cd8fe32edd982b8dcac52e54cb6f`
- **Affected:** `pecoff.c` on Windows, after the first backtrace.
- **Symptom:** the program crashes when it loads a DLL that libbacktrace cannot read, for example because its file name
  cannot be represented in the active code page.
- **Cause:** libbacktrace registers a function that Windows calls for every loaded DLL. This function used the data
  pointer as the error callback, so an error called an arbitrary address. The saved callback and data would not be safe
  either: they come from the first libbacktrace call and may no longer be valid. `backtrace_print`, for example, passes a
  local variable.
- **Fix:** ignore errors in this function. No caller is waiting for them.
- **Evidence:** a test program that loads such a DLL crashed before the fix and continues after it, on Windows x86-64 and
  arm64. The program is not part of the test suite.
- **Note:** we first suspected this bug to be the cause of issue #175. It is not; see
  [issues.md](issues.md).

#### `mdtest` fails on macOS

- **Commit:** `161ac252c7b34102f2a994e71d430c0167fecb29`
- **Affected:** only the test suite (`Makefile.am`).
- **Cause:** on macOS, debug information is read from a dSYM file. The Makefile creates one for every test that needs it,
  except for `mdtest`.
- **Fix:** create `mdtest.dSYM` too.

#### Memory leak in PR #70

- **Commit:** `ce1cb4dbfc102574ea5b964a59d2ffeba942cff1`, follow-up to [PR #70](https://github.com/ianlancetaylor/libbacktrace/pull/70)
- **Affected:** only the code of the PR (`elf.c`), not upstream `master`.
- **Cause:** if the debuglink names the file that contains it, `elf_try_debugfile` returns early without freeing the file
  name it has built.
- **Fix:** free the name before returning.

#### Wrong symbol addresses in PR #167 without `windows.h`

- **Commit:** `791deb82a16a0268791b2a1cde2ea9993a043171`, follow-up to [PR #167](https://github.com/ianlancetaylor/libbacktrace/pull/167)
- **Affected:** only the code of the PR (`pecoff.c`), when libbacktrace is built without `windows.h`.
- **Cause:** the PR uses the module handle as the base address of the symbols. Without `windows.h` the handle is always 0,
  so all symbol addresses would be too low by the preferred load address.
- **Fix:** without `windows.h`, keep using the preferred load address, as upstream does. This variant has only been
  compiled, not run.

#### DLLs loaded later are not found with PR #147

- **Commit:** `20168e543b822fc60cc0607e010e616e4988e9c4`, follow-up to [PR #147](https://github.com/ianlancetaylor/libbacktrace/pull/147)
- **Affected:** only the code of the PR (`pecoff.c`).
- **Symptom:** a normal program finds no symbols of DLLs that it loads after the first backtrace.
- **Cause:** the PR registers for DLL notifications only if the module is the executable. It checks this after the loop
  over all modules, which has overwritten the variable `module_handle` by then.
- **Fix:** check before the loop. In addition, look up the module by the full path of the file that was opened, and use
  the executable if there is no such module.
- **Evidence:** a test program on Windows x86-64 and arm64. Without the PR, a DLL did not find its own symbols, and the
  program crashed after unloading the DLL. The PR alone fixes both, but symbols of DLLs loaded later are missing. With the
  follow-up, all cases work. The program is not part of the test suite.
- **Remaining limitation of this commit:** if a DLL that contains libbacktrace passes no file name to
  `backtrace_create_state`, the program can still crash when it loads another DLL after unloading that one.
  libbacktrace has no function to undo the registration. Pass the file name of the DLL to avoid this. On `master`, the
  library removes its registrations itself when the DLL is unloaded, so the crash cannot happen there.

#### Missing function names if only another module has debug info

- **Commit:** `f8b14d4accebdd202861b2db5fa6be4157cb1068`
- **Affected:** `backtrace_full` and `backtrace_pcinfo` (`dwarf.c`), in a program without debug info that uses a shared
  library with debug info, such as the C library. `backtrace_print` is not affected: it looks up the symbol itself.
- **Symptom:** the callback gets no function name for the code of the program, although the symbol table has it.
- **Cause:** libbacktrace used the symbol table only if no module at all had debug info. As soon as one had some, it
  searched only the debug info.
- **Fix:** if there is no debug info for an address, look for a symbol.
- **Evidence:** a new test in `unittest.c`, which fails without the fix. `strippedtest_stripped` now also passes with
  AddressSanitizer. It failed there because it is then linked dynamically; normally it is linked statically.

#### Valid zstd debug sections are rejected or decoded wrongly

- **Commit:** `77d9d5fa4529e17cd10ab3697800be11dc1f1afe`
- **Affected:** `elf.c`, with debug sections compressed with zstd. **The data does not have to be corrupt.**
- **Symptom:** depending on the alignment of the compressed data in memory, libbacktrace finds no debug info, or silently
  decodes wrong data. The same file can work at one alignment and fail at another.
- **Cause:** zstd bit streams are read backward, in aligned words of four bytes. `elf_fetch_backward_init` first reads
  single bytes up to an aligned address. If the stream is shorter than that distance, it also took bytes in front of the
  stream.
- **Fix:** stop at the start of the stream.
- **Evidence:** of 1660 files compressed with zstd, 7 were rejected or decoded wrongly before the fix and none after it.
  A new sample in `zstdtest.c` fails without the fix; the test now decodes every sample at four different alignments.

#### Crashes and endless loops with corrupt zstd data

- **Commit:** `79b4a46ad4f65681a9314bee334e165f97c630d4`
- **Affected:** `elf.c`, with debug sections compressed with zstd.
- **Symptom and cause:** the decoder did not check
  - whether a stream still has the bits it needs: a shift by an invalid count;
  - whether a match reaches the literals that are still to be copied: overwritten data, or an endless loop;
  - for an offset of 0: an endless loop;
  - for four streams with less than 6 bytes of output: a write outside the buffer;
  - whether the byte for the number of sequences exists: a read outside the buffer.
- **Fix:** reject such data.
- **Evidence:** found by fuzzing. The four new samples in `zstdtest.c` cause errors in AddressSanitizer or
  UndefinedBehaviorSanitizer without the fix; without sanitizers they can go unnoticed. They cover missing bits, the
  match and the missing byte. The offset of 0 and the small output have no sample of their own.

#### Large numbers in LZMA data

- **Commit:** `d63a775d5bfd4c0696be85f0ca4ca460759d299e`
- **Affected:** `elf.c`, with `.gnu_debugdata` (minidebug info).
- **Cause:** `elf_lzma_varint` shifted in `int`, which is undefined for more than 31 bits and loses the upper part of a
  size of 2 GiB or more. Corrupt data could also use a match distance that had not been set yet.
- **Fix:** shift in 64 bits; initialize the distances.
- **Evidence:** the shift was found by fuzzing with UndefinedBehaviorSanitizer, the distances by static analysis. The
  test suite has no test for them.

#### Crashes with corrupt DWARF line tables

- **Commit:** `1ed62597defb296e1d3f673c6b4d41a4462e7eb4`
- **Affected:** `dwarf.c`, on all platforms.
- **Symptom and cause:**
  - a line range of 0, or 0 operations per instruction: division by zero;
  - a length that is larger than the section: a read outside the section;
  - a number of directories or files whose size overflows: a write outside the array;
  - a list of files without an end: a read outside the section;
  - a file defined in the line program of a unit without a directory: a NULL pointer.
- **Fix:** check these values. 0 operations per instruction is taken as 1; the others are errors, except for the missing
  directory, where the file name is used as it is.
- **Evidence:** the first three have new tests in `unittest.c`, which fail or crash without the fix.

#### Wrong memory accesses with corrupt DWARF offsets and strings

- **Commit:** `325dda4dfab44416670a4642f9cba209c56f52d4`
- **Affected:** `dwarf.c`, on all platforms.
- **Symptom and cause:** the offset of an entry in `.debug_str_offsets`, `.debug_addr` or `.debug_rnglists` could
  overflow and then pass the check. A string at the end of `.debug_str` or `.debug_line_str` without a terminating zero
  byte was read beyond the section.
- **Fix:** check without overflow; ignore what follows the last zero byte of a string section.
- **Evidence:** new tests in `unittest.c` for an index into `.debug_str_offsets` and for a string without an end, which
  fail without the fix.

#### Stack overflow with corrupt DWARF entries

- **Commit:** `537ce116e013d6294eab3a2f6468be3c89c68fc0`
- **Affected:** `dwarf.c`, on all platforms.
- **Symptom and cause:** entries that are nested very deeply, a function that refers to itself with
  `DW_AT_abstract_origin`, and a chain of `DW_FORM_indirect` each led to a recursion that used up the stack.
- **Fix:** at most 1024 levels of nesting and 64 references for one name; a loop for `DW_FORM_indirect`. Debug info beyond
  these limits is rejected as corrupt.
- **Evidence:** new tests in `unittest.c` for the nesting and for the reference. Both overflow the stack without the fix
  when built with AddressSanitizer.

#### Small bugs in the readers and the allocator

Found by static analysis; there are no tests for them.

- `e49e1cc0f658903eb75f8924389c17e80bf63eb6`: for an ELF file with more sections than fit in the ELF header, `elf_add` requested
  the size of a pointer instead of the size of the section header.
- `5bdd8e915a51078cb4f253685ffc0ff3b7a09662`: `pecoff.c` and `xcoff.c` could use the string table without having set it. In
  addition, `xcoff.c` computed the end of a section in 32 bits. The change in `xcoff.c` has only been compiled, on
  Linux, not run.
- `17ac1ec30d4cbbb0f635d222c768c14580d7eb69`: if `realloc` failed in `alloc.c`, the old memory block was lost.

#### Bugs in the readers found by small test files

We found the following 25 bugs while writing tests that create small ELF, Mach-O, PE/COFF and XCOFF files, cut them off,
change them byte by byte and look up an address in them. The full tests are made for the modernized project; the commit
`5b9498e41fc7a65f8601321aadddce6e238948b4` adds a short version of them to `test_format.c`. `make check` builds that
program once for each reader (`test_elf_32`, `test_elf_64`, `test_macho`, `test_pecoff`, `test_xcoff_32` and
`test_xcoff_64`), so that every reader is now tested on every platform. Two exceptions: on macOS the Mach-O reader, and
on Windows the PE/COFF reader, look at the modules of the running program and not at a file; there `test_macho` and
`test_pecoff` only create a state, as before.

Unless stated otherwise, "test" means a case in `test_format.c` that fails without the fix. All fixes were checked on
Linux x86-64 (GCC, Clang, with AddressSanitizer and UndefinedBehaviorSanitizer) and on i386; the test programs also ran
on Windows x86-64 under Wine. **The XCOFF reader has not been run on AIX**, only on these platforms with files that the
test writes.

Five of the bugs affect **valid files**: the checksum, SHA-256, the lines on 32-bit hosts, the empty tables and the
alignment. The others need a damaged or a specially crafted file. They matter for programs that create a backtrace of a
file they do not trust, or whose own file is damaged.

##### Debug file of another build is accepted

- **Commit:** `20cfa560a7a9145863eebaabf8a80545c5d20ad7`
- **Affected:** `elf.c`, with separate debug files found through `.gnu_debuglink`. **The file does not have to be
  corrupt.**
- **Symptom:** if the debug file belongs to another build of the program, libbacktrace uses it anyway and reports wrong
  functions and lines.
- **Cause:** the section has the name, a zero byte, zero bytes up to a multiple of four, and the checksum. `elf_add`
  rounded up the length of the name without its zero byte. If that length is a multiple of four, as in `app1.dbg`, it
  read the padding as the checksum. That is zero, which means "do not verify". One name in four is affected.
- **Fix:** count the zero byte.
- **Evidence:** the test uses names of four consecutive lengths, each with a right and a wrong checksum.

##### Minidebug info with a SHA-256 checksum is rejected

- **Commit:** `db94d08667eca2158f59483e392bfd59e7018aef`
- **Affected:** `elf.c`, with `.gnu_debugdata` that was compressed with `xz --check=sha256`.
- **Symptom:** libbacktrace finds no symbols from the minidebug info.
- **Cause:** the lower four bits of the stream flags are the type of the checksum, the upper four are reserved. The
  check for reserved bits used the mask `0xf8` and so rejected the types from 8 on. SHA-256 is type 10, and the decoder
  has a case for it.
- **Fix:** use the mask `0xf0`. As before, the decoder skips a SHA-256 checksum without verifying it.
- **Evidence:** a new sample in `xztest.c`, which fails without the fix.

##### String tables without an end

- **Commits:** `8066b4869bffb196622d0356c89acb3e8b976fab` (`elf.c`, section names and symbol names),
  `fd9a90e81559fbc8cedc1a7c317ee466bddf2689` (`macho.c`), `427b48e693f100f0aee9315011f2626da67ddb6f` (`pecoff.c`) and
  `557b5162e441c60520b4f3af6322f6f5d095cde0` (`xcoff.c`)
- **Symptom:** a read outside the string table, and possibly a crash.
- **Cause:** the readers checked that a name starts inside the string table, but not that it ends there. If the last
  byte of the table is not zero, `strcmp` and the caller's own functions read on behind it.
- **Fix:** reject a file with such a string table. The formats require the zero byte.
- **Evidence:** a test for each of the five tables.

##### Function descriptor at the end of `.opd`

- **Commit:** `12ec33d4237c5a17d69695fe6f07ce3e5ba20937`
- **Affected:** `elf.c`, with files for PowerPC64 and the old ABI (ELFv1).
- **Symptom:** a read of up to seven bytes behind the section, and a wrong address for the function.
- **Cause:** a symbol is there the address of a descriptor in `.opd`, which starts with the address of the code. The
  reader checked that the descriptor starts inside the section, but not that the address fits in.
- **Fix:** check the whole address. If it does not fit, the symbol keeps its own value.
- **Evidence:** a test with an intact descriptor and one that is cut off.

##### Name in `.gnu_debugaltlink` without an end

- **Commit:** `6f2c2a794213bf9b06e2072704750f3436bc9fa9`
- **Affected:** `elf.c`, with files processed by `dwz`.
- **Symptom:** libbacktrace opens a file whose name continues with the data behind the section.
- **Cause:** the name was stored before the check whether it ends inside the section.
- **Fix:** store it after the check, so that a name without an end is ignored.
- **Evidence:** in the test, the next section completes the name to that of a file that exists. Without the fix, its
  symbols are used.

##### Range check for ELF files in memory

- **Commit:** `0c58bc69aaaa9fe13c59f514dae70f18c412d150`
- **Affected:** `elf.c`, with the ELF file that comes out of `.gnu_debugdata`.
- **Symptom:** a read outside the memory block.
- **Cause:** `elf_get_view` added the offset and the size of a section. With a very large size the sum overflows and
  passes the check.
- **Fix:** subtract instead of add.
- **Evidence:** found by reading the code. **There is no test:** it would need a crafted file inside LZMA data.

##### Debug sections that cannot be in the file

- **Commits:** `509b783eede9ceb8f7e47c9163acbb99818cb000` (`elf.c`, and the function `libbacktrace_is_file_range` in
  `internal.h`), `d8ef5a67d050210d709dd1dc39ac1265a33bf3f0` (`pecoff.c`) and `fe7a808c123ee96fd35a69ddf959112361302e78`
  (`xcoff.c`)
- **Symptom:** a read outside the debug sections, and possibly a crash.
- **Cause:** the readers read all debug sections as one block, from the lowest offset to the highest end. They used the
  offset 0 for "not set yet". If a section really has the offset 0, the block can start at a later section, and the data
  of the first one is then in front of it. In addition, an end that overflows `off_t` was not taken into account.
- **Fix:** reject a debug section with a size if its offset is 0, where the file header is, or if its end does not fit
  in `off_t`.
- **Evidence:** a test with the offset 0 for each format; for 64-bit ELF also one with an end that overflows.

##### Mach-O load commands of the wrong size

- **Commit:** `a25552b3d114118dc94c97f811b8fc74d3e42700`
- **Affected:** `macho.c`.
- **Symptom:** a read behind the load commands.
- **Cause:** the reader only checked that the first eight bytes of a load command are there. It then copied the whole
  structure for the type of the command, which has up to 72 bytes, whatever size the command stated.
- **Fix:** reject a load command that is smaller than its structure or that ends behind the load commands.
- **Evidence:** a test for each of the two cases.

##### PE/COFF symbol names without a string table

- **Commit:** `9009fcbc0f5dbf5b51efbb3ed7330360015a12d6`
- **Affected:** `pecoff.c`.
- **Symptom:** a symbol gets a NULL pointer or an address close to it as its name; the caller can crash when using it.
- **Cause:** a string table with nothing but its own length of four bytes is not read, so its address is NULL. A symbol
  with an offset from 0 to 3 passed the check against the length.
- **Fix:** use an empty name.
- **Evidence:** a test. Without the fix, the callback gets a NULL pointer.

##### PE/COFF section names with seven digits

- **Commit:** `539b68985311d3a49abe227bbd659ac105131606`
- **Affected:** `pecoff.c`.
- **Symptom:** libbacktrace does not recognize a debug section, or finds no debug info.
- **Cause:** a long section name is given as a slash and the offset in the string table, in a field of eight bytes. With
  seven digits the field has no zero byte. `atoi` read on in the next field, the size of the section, and took bytes
  that happen to be digits as part of the number.
- **Fix:** copy the digits and add the zero byte.
- **Evidence:** a test with a section size that consists of digits. A file needs a string table of about 1 MB for an
  offset with seven digits, unless it is padded with zeros as in the test.

##### Lines in 64-bit XCOFF files on 32-bit hosts

- **Commit:** `07d94a6b9bcb9c0cc6397368a8fdf7eca80c21ef`
- **Affected:** `xcoff.c`, if a 32-bit program reads a 64-bit XCOFF file. This does not happen on AIX, where a program
  and its file have the same size.
- **Symptom:** the line is always the first line of the function minus one.
- **Cause:** the address to look up has 32 bits, and it was compared with a 64-bit address that was not reduced to the
  same size.
- **Fix:** compare both as `uintptr_t`.
- **Evidence:** the existing line tests now also run on i386 and fail there without the fix.

##### XCOFF string table with a negative size

- **Commit:** `3de87be4ca393f16e571a5beadb7653c8b394c31`
- **Affected:** `xcoff.c`.
- **Symptom:** a crash.
- **Cause:** the size of the string table is a signed number. If it is negative, the table is not read, but the size was
  passed on as a very large positive number. Every symbol name then pointed into unmapped memory. Sizes from 1 to 4 had
  the same effect for the offsets 0 to 3.
- **Fix:** if the table is not read, its size is 0, and symbols have no names.
- **Evidence:** the test crashes without the fix.

##### XCOFF symbols without their auxiliary entry

- **Commit:** `4dc1e25ee9045481d972f95c5d7208eb929357d0`
- **Affected:** `xcoff.c`.
- **Symptom:** a read behind the symbol table; wrong sizes, file names or lines.
- **Cause:** a symbol states how many auxiliary entries follow it. For the last symbol, the reader did not check that
  they exist.
- **Fix:** ignore a function without its auxiliary entry. For a file or the start of a function, do not use the entry.
- **Evidence:** a test with a symbol table that ends after a function symbol.

##### XCOFF functions with a wrong section number

- **Commit:** `f92541993d4ea1210a28f13e7c9d111ae539c068`
- **Affected:** `xcoff.c`, with files that have XCOFF line numbers.
- **Symptom:** a crash.
- **Cause:** the section number of a function was used as an index into the section headers without checking its upper
  limit.
- **Fix:** ignore functions with a section number that does not exist.
- **Evidence:** the test crashes without the fix.

##### XCOFF line pointer with an overflow

- **Commit:** `060d5f8c7fe489a14911552e4d173b3adfa3cef6`
- **Affected:** `xcoff.c`, with 64-bit files, or 32-bit files on 32-bit hosts.
- **Symptom:** lines are read from outside the line number table, which gives wrong lines or a crash.
- **Cause:** the check added the size of an entry to the pointer. With a pointer close to the largest number the sum
  overflows and passes the check.
- **Fix:** subtract instead of add.
- **Evidence:** a test. Without the fix, the 64-bit variant reports an arbitrary line; the 32-bit variant is only
  affected on 32-bit hosts.

##### XCOFF include files without a name

- **Commit:** `b2f90b614506d87fe353b5bb2a3f7e005de03738`
- **Affected:** `xcoff.c`, with files that have XCOFF line numbers.
- **Symptom:** a crash in `strcmp`.
- **Cause:** the name of an include file is NULL if its offset is outside the string table. The lookup of a line did not
  expect that.
- **Fix:** ignore the include file and report the source file of the function.
- **Evidence:** the test crashes without the fix.

##### Search in empty XCOFF tables

- **Commit:** `d1a02d749ddc004198942c7bd22b8f446da95c06`
- **Affected:** `xcoff.c`, with **valid files** that have line numbers but no function or no include file.
- **Symptom:** none known. Passing NULL to `bsearch` is undefined, even for zero elements.
- **Fix:** do not search if there is nothing to search in.
- **Evidence:** UndefinedBehaviorSanitizer reports the test without the fix. Without the sanitizer the test passes
  either way.

##### Size of tables on 32-bit hosts

- **Commit:** `1cadd4bbf620db93eb76035e646ca403f694ca9c`
- **Affected:** all four readers, on hosts with a 32-bit `size_t`.
- **Symptom:** a read far outside the data, and a crash.
- **Cause:** the number of symbols, section headers or line numbers was multiplied by the size of an entry in 32 bits.
  If the product overflows, too little is read, but the reader still goes through all entries.
- **Fix:** multiply in 64 bits. The function that reads the data already rejects a size that does not fit in `size_t`.
- **Evidence:** a test for each format. On i386 without the fix, `test_macho` crashes. The other three end with an error
  either way, so for them the tests do not prove the fix.

##### Structures that are not aligned

- **Commit:** `cfe6b72f6e9bfa673204728d8655b149f4c73947`
- **Affected:** `elf.c`, `pecoff.c` and `xcoff.c`, also with **valid files**.
- **Symptom:** none on x86 and arm64. On a machine that requires alignment, the program can crash.
- **Cause:** the readers use section headers, symbols and line numbers directly where they are in the file. Nothing
  guarantees their alignment, and the line numbers of 64-bit XCOFF files, with 12 bytes each, can never all be aligned
  to 8 bytes.
- **Fix:** declare these structures as packed, as other structures in the readers already are, and copy the checksum of
  `.gnu_debuglink`. The 64-bit section header of XCOFF now names its last four bytes, which had been padding.
- **Evidence:** UndefinedBehaviorSanitizer reports the tests without the fix: those for XCOFF with every file, those for
  ELF and PE/COFF with files whose headers are moved by one byte. Without the sanitizer they pass either way.

##### `test_elf_32` tested the 64-bit reader

- **Commit:** `a486bf470b810fef40975f5ac902f3ff2ab82918`
- **Affected:** only the test suite (`Makefile.am`, `Makefile.in`).
- **Symptom:** on a 64-bit host, `test_elf_32` tested the 64-bit reader a second time; on a 32-bit host, `test_elf_64`
  tested the 32-bit one. A bug in the other reader could not be found.
- **Cause:** the rule that creates `elf_32.c` puts the size in the place of an `#error` line. The preprocessor skips
  that line if `configure` has already set a valid size.
- **Fix:** set the size directly behind the include of `config.h`, for XCOFF too.
- **Evidence:** the new tests write a 32-bit file for `test_elf_32`, and it was rejected with "unexpected ELF class"
  without the fix.

#### Crash without an error callback

- **Commit:** `074df5f31866494c66cd63d507c95196cf8628f4`
- **Affected:** every public function that takes an error callback, on all platforms.
- **Symptom:** the program crashes with a jump to address 0 if it passes NULL as the error callback and an error occurs,
  for example an unsupported flag in `backtrace_create_state`.
- **Cause:** `backtrace.h` says that the callback is called "if not NULL", but the library calls it without a check.
- **Fix:** the public functions replace NULL with a callback that does nothing.
- **Evidence:** a new test in `test_format.c`. Without the fix, all seven `test_*` programs built from it fail. The
  change in `nounwind.c` has been compiled but not tested on this branch.

### Changes in behavior

Five fixes change results that callers can see:

- **#72/#91:** file names that were reported relative to the compilation directory are now absolute. They stay relative
  if the compilation directory itself is relative, for example because of `-ffile-prefix-map`.
- **#60:** the `skip` argument of `backtrace_full` and `backtrace_print` now counts inlined functions as separate frames.
  Callers that adjusted `skip` to work around the old behavior must undo that. `backtrace_simple` is unchanged.
- **Function names from the symbol table** (`f8b14d4`): the callback of `backtrace_full` and `backtrace_pcinfo` can now
  get a function name without a file name and line number where it got no name before. `backtrace_print` now also prints
  the offset from the symbol (`main+0x56`) if no module has debug info; before, it printed only the name.
- **Damaged files** (`8066b48`, `a25552b` and others): a file with a string table without an end, a load
  command of the wrong size or a debug section outside the file is now rejected as a whole, with a call of the error
  callback. Before, libbacktrace could still return symbols from it if nothing crashed.
- **Checksum of debug files** (`20cfa56`): a debug file that does not belong to the program is no longer used. A program
  that relied on it gets no file names and lines any more.
