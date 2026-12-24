# libbacktrace

> **Branch `upstream-fixes`:** libbacktrace plus reviewed bug fixes that are still missing from the
> [original repository](https://github.com/ianlancetaylor/libbacktrace).
> Purpose, rules and contents: [BRANCH.md](BRANCH.md).

A C library that may be linked into a C/C++ program to produce symbolic backtraces

## About this fork

This is a fork of [ianlancetaylor/libbacktrace](https://github.com/ianlancetaylor/libbacktrace), the original
repository, called "upstream" below. The fork has two goals:

- **Modernization:** the project will move to a modern build system and a new directory structure. This work is planned
  and has not started yet: the source code on `master` is still the same as upstream and is built with `configure` and
  `make`.
- **Earlier bug fixes:** reviewed fixes that upstream has not merged yet are available on a separate branch.

It is not an official libbacktrace release. The library itself is the work of Ian Lance Taylor and the libbacktrace
contributors.

### Branches

All three branches are permanent.

| Branch | Content | Build system and directories |
|---|---|---|
| `master` | The modernized project; main branch of this fork | New (planned) |
| [`upstream-master`](https://github.com/dirkjink/libbacktrace/tree/upstream-master) | Unmodified copy of the upstream `master` branch; points to its head | Original |
| [`upstream-fixes`](https://github.com/dirkjink/libbacktrace/tree/upstream-fixes) | Upstream plus reviewed bug fixes, described in its [BRANCH.md](https://github.com/dirkjink/libbacktrace/blob/upstream-fixes/BRANCH.md) | Original |

### Staying in sync with upstream

1. `upstream-master` follows the upstream `master` branch commit by commit. It should always point to the head of that
   branch, and so documents the current state of upstream. No changes are made there, not even to its README.
2. New upstream changes are merged from `upstream-master` into `master` regularly and adapted to the new structure where
   necessary.

`master` is therefore in sync with upstream in content, but its files and history differ. To see how it differs from the
original, compare it with `upstream-master`:

```sh
git diff upstream-master...master
```

To check whether `upstream-master` is up to date, compare the two commit hashes. They must be the same:

```sh
git ls-remote https://github.com/ianlancetaylor/libbacktrace.git refs/heads/master
git ls-remote https://github.com/dirkjink/libbacktrace.git refs/heads/upstream-master
```

To update it:

```sh
git fetch https://github.com/ianlancetaylor/libbacktrace.git master
git switch upstream-master
git merge --ff-only FETCH_HEAD
git push origin upstream-master
```

`--ff-only` never creates a merge commit: if the two branches have diverged, the command fails. Afterwards, compare the
hashes again.

### Which branch to use

- For the original, unmodified library, use upstream itself or `upstream-master`.
- For the original build system with additional bug fixes, use `upstream-fixes`.
- For the modernized project, use `master`. Until the modernization starts, it offers nothing beyond `upstream-master`.

## About the library

Initially written by Ian Lance Taylor <iant@golang.org>.

This is version 1.0.
It is likely that this will always be version 1.0.

The libbacktrace library may be linked into a program or library and
used to produce symbolic backtraces.
Sample uses would be to print a detailed backtrace when an error
occurs or to gather detailed profiling information.

In general the functions provided by this library are async-signal-safe,
meaning that they may be safely called from a signal handler.
That said, on systems that use `dl_iterate_phdr`, such as GNU/Linux,
the first call to a libbacktrace function will call `dl_iterate_phdr`,
which is not in general async-signal-safe.  Therefore, programs
that call libbacktrace from a signal handler should ensure that they
make an initial call from outside of a signal handler.
Similar considerations apply when arranging to call libbacktrace
from within malloc; `dl_iterate_phdr` can also call malloc,
so make an initial call to a libbacktrace function outside of
malloc before trying to call libbacktrace functions within malloc.

The libbacktrace library is provided under a BSD license.
See the source files for the exact license text.

The public functions are declared and documented in the header file
backtrace.h, which should be #include'd by a user of the library.

Building libbacktrace will generate a file backtrace-supported.h,
which a user of the library may use to determine whether backtraces
will work.
See the source file backtrace-supported.h.in for the macros that it
defines.

As of July 2024, libbacktrace supports ELF, PE/COFF, Mach-O, and
XCOFF executables with DWARF debugging information.
In other words, it supports GNU/Linux, *BSD, macOS, Windows, and AIX.
The library is written to make it straightforward to add support for
other object file and debugging formats.

The library relies on the C++ unwind API defined at
https://itanium-cxx-abi.github.io/cxx-abi/abi-eh.html
This API is provided by GCC and clang.
