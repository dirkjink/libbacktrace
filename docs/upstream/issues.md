# Open upstream issues: relevance and solutions

> Copy of [`UPSTREAM-ISSUES.md`](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/UPSTREAM-ISSUES.md) from the branch `upstream-fixes`, as of 2026-12-24. It is maintained there. "This branch"
> means `upstream-fixes`, and file names and commands refer to its directory structure. `master` means the
> unmodified upstream state, now on the branch `upstream-master`.

As of 2026-12-24. Source: `ianlancetaylor/libbacktrace`, 35 open issues.
Base: `master` = `0b9b49cf4a2c9229fc052d6716e1528b2f23e91a`, identical to the upstream `master`. Every bug that is open
there therefore also affects this fork.
Supplements the report [pull-requests.md](pull-requests.md).

## Result

| Group | Issues |
|---|---|
| **1. Solvable with a PR** (5) | #65, #139, #155, #170, #186 |
| **2. Own solution, tried out** (8) | #60, #72, #91, #134, #149, #152, #154, #163 |
| **3. Windows/macOS: solution clear, not testable here** (5) | #126, #157, #172, #173, #175 |
| **4. Enhancement or documentation** (7) | #67, #73, #78, #108, #114, #133, #176 |
| **5. No action needed for now** (10) | #12, #79, #83, #109, #121, #123, #135, #151, #158, #174 |

The most important ones are #149 (crash and infinite loop when out of memory), #60 (frames skipped incorrectly), #72/#91
(relative paths), and #155 and #186, which are already covered by PRs.

**Scope of testing:** Ubuntu 24.04, GCC 13.3, x86-64. "Tried out" means that a prototype was built and the bug compared
with and without the change. The prototypes for #60, #72, #149 and #154 pass `make check` with 42 of 42. Windows, macOS,
OpenBSD, ARM and PowerPC were not available.

## Commits on this branch

These issues are addressed in the branch `upstream-fixes`:

| Issue | Commit on `upstream-fixes` | Source |
|---|---|---|
| #139 | `7c85b891c433f649ac7e038f05e814cefae6cc2c` | PR #184 |
| #155 | `fb16bb9d3849f2d5be1d8e96c32659644ce9fe42` | PR #183 |
| #170 | `26da13346806430304bbfa7cb8693b6357ed93b2`<br>`6d928099f90805faaae8a0e43c0d303f4304936f` | PR #171 |
| #186 | `22561f46386271c0f728b5e4241f99e6fc8ed856` | PR #187 |
| #60 | `32d0ce7ccb680f1e247ca0fff42e0685587d6ad9` | Own fix |
| #72, #91 | `b31b7732847f8de7dca494163c1363381c661e7f` | Own fix |
| #134 | `8c35e3c5e0cd8d766772b65926a4fa9b4ab8d51c` | Own fix |
| #149 | `ecd4b24cc4df3e8e198f2e8eceeca136cff20997` | Own fix |
| #154 | `2c97083816bd5e5e0fbf29621a02fe38b562f880` | Own fix |
| #163 | `b9226e825b4c7ba7ab44e69cc1d9a412feff69db` | Own fix |
| #172 | `932a79de44559a51a3bc98d60fc5627242580481` | Patch by Bruno Haible from the issue |
| #173 (partly) | `47202eb476d9c45769f5a1ee009fe7b433541038`<br>`791deb82a16a0268791b2a1cde2ea9993a043171` | PR #167 |
| #173 (`ttest`) | `50a55956f67a784c936de7e7bee8089ffd9a22d4` | Own fix |
| #152 | `2a96f4b84188b48842f1a72f7feb6ce9ce56b12c` | Own fix |
| #174 | `775a311c51eb71e2f122a92b47c3ed0f9cb4f681` | Own fix |
| #175 | `775a311c51eb71e2f122a92b47c3ed0f9cb4f681`<br>`cdbba4fa9dafb98a0213e7592e25a978ba26f77a` | Own fix |

The bugs in #173 are fixed: 7 of the 9 failing tests now pass. The two debuglink tests remain. They need external debug
files for PE/COFF, which we treat as a new feature, not as a bug; it is deferred. [upstream-fixes.md](upstream-fixes.md) describes the
cause of the `ttest` crash.

#126 stays open for now for lack of resources: a fix has to be tested on macOS, and macOS runners are often not
available.

#163 was only checked with LTO on x86-64, not on powerpc64. #172 is confirmed by the CI workflow: on Windows, `make check`
aborts without the fix and runs all tests with it.

#60 and #72/#91 change behavior that callers can see; see [upstream-fixes.md](upstream-fixes.md).

**Not included yet:** #65 (needs PR #92), and all issues from groups 3 to 5 except #172, #174, #175 and part of #173.

## 1. Solvable with a PR

| Issue | Problem | Solution |
|---|---|---|
| #155 | Deep recursion with nested address ranges, stack overflow in fibers | PR #183 (iterative). Not #156, which is defective |
| #170 | Sorting becomes quadratic, 12 s for large Go programs | PR #171 |
| #186 | Wrong symbol names with LLVM coverage | PR #187 (still a draft) |
| #139 | Inline functions missing compared to `addr2line` | PR #184. The reporter names an empty range as the cause, which is exactly what the PR skips |
| #65 | pkg-config file | PR #92 after changes |

## 2. Own solution, tried out

### #149 – Crash when out of memory
**Cause:** If an allocation fails, `free_line_header` frees a NULL pointer. The `mmap` allocator (`mmap.c`) then writes
to address 0. This affects DWARF 2 to 4.
**Proposal in the issue:** NULL checks in `free_line_header`.
**Better:** one check in `backtrace_free`, as in `free`. It covers all callers:

```c
if (addr == NULL)
  return;
```

**Evidence:** 2000 runs, each failing from a different memory allocation onward. Before: at least 43 crashes, plus
infinite loops. After: neither.

### #60 – `skip` skips too many frames
**Cause:** `backtrace_full` counts physical frames. If several functions are inlined into one frame, they all disappear
at once. Upstream itself calls this behavior a bug.
**Solution:** Physically skip only the function's own frame, and count all others through an intermediate callback.
MOREDATA and the error callback must be passed through.
**Evidence** for `main` → `mid` → `inner` (inlined), `skip=1`:
before `__libc_start_call_main …`, after `mid main __libc_start_call_main …`.
**Note:** Behavior changes for programs that work around the bug with adjusted values. Skipped frames are now
symbolized as well. `backtrace_simple` is unchanged.

### #72 and #91 – Relative instead of absolute paths
**Cause:** If the directory in the line table is itself relative (`..`), the compilation directory is not prepended.
**Solution:** Join relative directories and file names with `comp_dir`, in `read_v2_paths` and `read_lnct`.
Exception: if `comp_dir` is itself relative, for example because of `-ffile-prefix-map`, the path is left unchanged.
**Evidence** (DWARF 4 and 5): `../sub/r.c` → `/…/build/../sub/r.c`.
**Note:** Reported paths change. The change touches the same place as PR #181 and should be made after it.

### #154 – `b3test_dwz_buildidfull` fails sporadically
**Cause:** With parallel `make`, the rules `%_buildid` and `%_buildidfull` write the same debug file. A test can read it
while it is only half written.
**Solution:** In `install-debuginfo-for-buildid.sh.in`, write to a temporary file first, then rename it:

```sh
$objcopy --only-keep-debug $src $dst.$$
mv -f $dst.$$ $dst
```

**Evidence:** Incomplete files read: 4 of 46 before, 0 of 42 after. The test failure itself did not occur here, because
`dwz` is not installed.

### #152 – Tests fail with LTO
Reproduced: 5 failures with `-O3 -flto`. Only tests are affected, not the library. Two causes:
- GCC clones test functions (`f3.constprop.0`). **Solution:** add the `noipa` attribute to the test functions. This
  leaves 1 failure. Add a guard for compilers without `noipa`.
- `mtest_minidebug` fails because LTO turns `global` into a local symbol. **Solution:** see #163.

### #163 – `mtest_minidebug` on powerpc64
**Cause (test, not library):** The `awk` filter in `Makefile.am` only accepts symbols of types `T`, `t` and `D`. With
ELFv1, function symbols are in the data section `.opd`; static ones very probably have type `d` there and are dropped.
This fits the fact that only the static test functions are missing.
**Solution:** Also accept `$$2 == "d"` in `%_minidebug` and `%_minidebug2`.
**Evidence:** Fixes the similar LTO failure from #152 on x86-64. Not checked on powerpc64.

### #134 – `--sysroot` missing when linking
**Cause:** The bundled, very old `ltmain.sh` drops `--sysroot` when linking the shared library.
**Proposal in the issue:** `autoreconf --install --force`, that is, a newer libtool. This diverges from GCC.
**Better:** In `ltmain.sh`, add the pattern `--sysroot=*` to the list of options that are passed through (one line).
**Evidence:** The option is missing from the link command before and present after.
**Workaround without a change:** `CC="gcc --sysroot=…"`.

## 3. Windows and macOS: solution clear, not testable here

**#172 – `make check` aborts on MSYS2.** A patch by Bruno Haible is attached to the issue: `%_gnudebuglink` and
`%_gnudebuglinkfull` must depend on `%$(EXEEXT)`. Small and sound; adopt it.

**#173 – 9 test failures on MSYS2/x86_64.** Three causes:
- 5 tests (`btest`, `dwarf5`, `mtest` and variants) always find the wrong symbol `register_frame_ctor`. This exactly
  matches the wrong base address under ASLR that **PR #167** fixes.
- 2 tests need `.gnu_debuglink` for PE, which is missing (starting point: PR #159, reworked). This is a new
  feature, not a bug, and is deferred. Until then, the CI workflow lists these tests as known failures.
- 2 tests (`ttest`) crash because of a race during the initialization. The bug from #175 is not the cause. Fixed; see
  [upstream-fixes.md](upstream-fixes.md).

**#175 – Crash of `backtrace_print` on Windows/arm64.** Fixed. Cause: `configure` did not recognize arm64 object files
(`filetype.awk`), so libbacktrace was built without PE/COFF support. The replacement code in `unknown.c` did not set
`syminfo_fn`, and `backtrace_print` called this NULL pointer.
**Solution:** recognize the machine type in `filetype.awk`, and set `syminfo_fn` in `unknown.c`. The second fix also
prevents the crash on any other platform that `configure` does not know.
The bug in the DLL notification code that was suspected at first is a separate one. It is fixed too; see
[upstream-fixes.md](upstream-fixes.md).

**#157 – No information about third-party DLLs.** Solution in two steps: report module names (see #108), then read names
from the export table as a substitute for missing symbols.

**#126 – dSYM not found for macOS app bundles.** Open for now for lack of resources to test on macOS.
`macho_add_dsym` only searches next to the program file.
**Solution:** If nothing is found there, search the path upward for `<Name>.app/Contents/MacOS/` and open
`<Name>.app.dSYM/Contents/Resources/DWARF/<program>`. Do the same for `.framework`. The existing UUID check prevents
false matches. The reporter confirmed the target path.

## 4. Enhancement or documentation

**#176 – Libraries loaded later with `dlopen`.** Reproduced: with an existing state the function is not resolved, with a
new state it is. Upstream is waiting for a new interface, `dl_events_subscribe`, which does not exist in glibc yet.
**Own proposal:** If a lookup fails, call `_dl_find_object` (glibc 2.35 and later). It provides the path and base address
of the module, which is then added once with `elf_add`. So far, only the fact that the function returns the necessary
data has been checked. Locking with multiple threads and unloaded libraries are still open questions. High benefit for
programs with plugins.

**#108 – Library name for each frame.** Proposal: add a field for the module path to `struct backtrace_moredata` and
increment the version. The structure is explicitly designed to be extended. This is simpler than the new functions
proposed in the issue. Until then, `dladdr` helps. This deviates from the upstream interface, so it should preferably be
proposed there first.

**#133 – Operation in a sandbox.** Checked with `strace`: after a first call, the library opens no more files, not even
for other source files. `mmap` may still be needed. Solution: document in the README that one call to `backtrace_pcinfo`
before the sandbox is enabled is sufficient. A separate preload function is unnecessary.

**#114 – Empty backtrace on 32-bit ARM.** The program lacks unwind data. Solution according to the discussion: compile the
application with `-fasynchronous-unwind-tables` (or `-funwind-tables`). Add this to the README.

**#78 – No debug information on macOS.** The reporter found the solution: run `dsymutil <program>`. Add this to the
README. Reading directly from the object files would be considerably more work.

**#67 and #73 – Versions and tags.** Upstream rejects this ("always use HEAD"). This fork can assign its own tags, such as
`v1.0.0-dirkjink.1`. This makes sense together with a release workflow and is needed for PR #92.

## 5. No action needed for now

| Issue | Reason and possible approach |
|---|---|
| #12 | CMake: double maintenance effort. If needed, use PR #132 as a starting point |
| #79 | debuginfod: network access is incompatible with signal handlers. An optional callback that returns a file descriptor for a build ID would be conceivable |
| #151 | Symbolization outside the process: upstream is skeptical. Conceivable: a state without self-inspection plus a function "add file with base address" |
| #121 | JIT code: possible via the GDB interface `__jit_debug_descriptor` and `elf_add` from memory. High effort, specialized need |
| #109 | Missing lines for templates: not reproducible with GCC 13, neither with the July 2023 version nor today. Reported with GCC 10. Probably related to #137 or PR #183 |
| #83 | `dl_iterate_phdr` missing at run time: consistent with different uClibc versions on the build and target systems. Question to the reporter unanswered since 2024 |
| #123 | macOS 12: according to upstream, the rest is due to `dsymutil` lacking DWARF 5 support. Workaround: `libbacktrace_cv_lib_dwarf5=no ./configure` |
| #158 | macOS arm64, `DW_FORM_addrx`: no longer occurs for the reporter, cause unknown |
| #135 | OpenBSD: some failures disappear with GNU Binutils. 4 build ID failures remain, cause unknown without a test system |
| #174 | Windows arm64: 2 `edtest` failures. Fixed: same cause as #175. Without PE/COFF support there is no debug information, and most other tests skipped their contents |

## Proposed approach

1. Adopt the PRs from group 1 as described in [pull-requests.md](pull-requests.md).
2. **Small, low-risk fixes:** #149, #154, #163, #134, #172.
3. **Behavior changes:** #72/#91 (after PR #181) and #60, each with a new test.
4. **Documentation:** add #78, #114 and #133 to the README.
5. **Test suite:** LTO fix #152, useful as a separate CI run.
6. **Windows:** #173 and #175 together with PR #167, once a Windows test environment (CI) is available.
7. **Decide afterwards:** #176 and #108.

The solutions for #60, #72, #134, #149, #154 and #163 are also of interest to upstream. If they are submitted and
accepted there, the fork does not have to maintain them permanently.
