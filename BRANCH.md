# Branch `upstream-fixes`

> Copy of [`BRANCH.md`](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/BRANCH.md) from the branch `upstream-fixes`, as of 2026-12-24. It is maintained there. "This branch"
> means `upstream-fixes`, and file names and commands refer to its directory structure.

This branch is permanent. It contains libbacktrace as found in the original repository **plus** reviewed bug fixes that
have not been merged there yet.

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

## What belongs here

- Open upstream PRs that have been reviewed and found to be good
- Our own fixes for open upstream issues
- Tests and documentation for these fixes
- The CI workflow that tests this branch

New features unrelated to an upstream PR or issue, pure reformatting and unreviewed changes do **not** belong here. The
smaller the difference, the easier it is to stay in sync with upstream.

The reasons for the selection are documented here:

- [UPSTREAM-PRS.md](UPSTREAM-PRS.md): assessment of the open pull requests
- [UPSTREAM-ISSUES.md](UPSTREAM-ISSUES.md): assessment of the open issues, with solutions

## Rules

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

### Open and deferred

As of 2026-12-24:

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
  [UPSTREAM-ISSUES.md](UPSTREAM-ISSUES.md).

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
- **Remaining limitation:** if a DLL that contains libbacktrace passes no file name to `backtrace_create_state`, the
  program can still crash when it loads another DLL after unloading that one. libbacktrace has no function to undo the
  registration. Pass the file name of the DLL to avoid this.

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

### Changes in behavior

Three fixes change results that callers can see:

- **#72/#91:** file names that were reported relative to the compilation directory are now absolute. They stay relative
  if the compilation directory itself is relative, for example because of `-ffile-prefix-map`.
- **#60:** the `skip` argument of `backtrace_full` and `backtrace_print` now counts inlined functions as separate frames.
  Callers that adjusted `skip` to work around the old behavior must undo that. `backtrace_simple` is unchanged.
- **Function names from the symbol table** (`f8b14d4`): the callback of `backtrace_full` and `backtrace_pcinfo` can now
  get a function name without a file name and line number where it got no name before. `backtrace_print` now also prints
  the offset from the symbol (`main+0x56`) if no module has debug info; before, it printed only the name.
